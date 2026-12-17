#include "callbacks.hxx"

#include "js-data.hxx"

enum class CredentialKind { userpass, sshAgent, sshKey, sshMemory, username, systemDefault };

struct Credential {
	[[= s::enumeration(
		s::choice("userpass", CredentialKind::userpass),
		s::choice("ssh-agent", CredentialKind::sshAgent),
		s::choice("ssh-key", CredentialKind::sshKey),
		s::choice("ssh-memory", CredentialKind::sshMemory),
		s::choice("username", CredentialKind::username),
		s::choice("default", CredentialKind::systemDefault)
	)]] CredentialKind type;
	[[= s::string().optional()]] std::optional<std::string> username;
	[[= s::string().optional()]] std::optional<std::string> password;
	[[= s::string().optional()]] std::optional<std::string> publicKey;
	[[= s::string().optional()]] std::optional<std::string> privateKey;
	[[= s::string().optional()]] std::optional<std::string> passphrase;
};

struct CredentialTypeName {
	std::string_view name;
	git_credential_t type;
};

static constexpr CredentialTypeName CredentialTypes[] = {
	{"userpass", GIT_CREDENTIAL_USERPASS_PLAINTEXT},
	{"ssh-key", GIT_CREDENTIAL_SSH_KEY},
	{"ssh-custom", GIT_CREDENTIAL_SSH_CUSTOM},
	{"default", GIT_CREDENTIAL_DEFAULT},
	{"ssh-interactive", GIT_CREDENTIAL_SSH_INTERACTIVE},
	{"username", GIT_CREDENTIAL_USERNAME},
	{"ssh-memory", GIT_CREDENTIAL_SSH_MEMORY},
};

void RemoteCallbacks::apply(git_remote_callbacks &callbacks) {
	callbacks.payload = this;
	callbacks.push_update_reference = pushUpdateReference;

	if (onCredentials)
		callbacks.credentials = credentials;

	if (onProgress)
		callbacks.transfer_progress = transferProgress;

	if (onSidebandProgress)
		callbacks.sideband_progress = sidebandProgress;
}

void RemoteCallbacks::check(int result) {
	if (error)
		throw *error;

	::check(env, result);

	if (rejections.empty())
		return;

	std::string message = "The remote rejected";

	for (std::size_t i = 0; i < rejections.size(); i++)
		message += (i ? ", " : " ") + rejections[i];

	throw Error::New(env, message);
}

template <typename Callback> int RemoteCallbacks::guard(Callback &&callback) {
	if (error)
		return GIT_EUSER;

	try {
		HandleScope scope(env);
		return callback();
	} catch (const Error &thrown) {
		error = thrown;
	} catch (const std::exception &thrown) {
		error = Error::New(env, thrown.what());
	}

	return GIT_EUSER;
}

int RemoteCallbacks::createCredential(
	git_credential **out,
	const char *url,
	const char *username,
	unsigned int allowed
) {
	Array allowedTypes = Array::New(env);

	for (const auto &entry : CredentialTypes) {
		if (allowed & entry.type)
			allowedTypes.Set(allowedTypes.Length(), String::New(env, std::string(entry.name)));
	}

	Value returned = onCredentials->Call({String::New(env, url), fromNullableString(env, username), allowedTypes});

	if (returned.IsUndefined() || returned.IsNull())
		return GIT_PASSTHROUGH;

	Credential credential = s::parse<Credential>(returned);
	std::string typeName = returned.As<Object>().Get("type").As<String>().Utf8Value();

	auto require = [&](const std::optional<std::string> &value, std::string_view name) {
		if (!value)
			throw TypeError::New(
				env, "Credential." + std::string(name) + " is required for '" + typeName + "' credentials"
			);

		return value->c_str();
	};

	auto optional = [](const std::optional<std::string> &value) { return value ? value->c_str() : nullptr; };

	switch (credential.type) {
		case CredentialKind::userpass:
			return git_credential_userpass_plaintext_new(
				out, require(credential.username, "username"), require(credential.password, "password")
			);
		case CredentialKind::sshAgent:
			return git_credential_ssh_key_from_agent(out, require(credential.username, "username"));
		case CredentialKind::sshKey:
			return git_credential_ssh_key_new(
				out,
				require(credential.username, "username"),
				optional(credential.publicKey),
				require(credential.privateKey, "privateKey"),
				optional(credential.passphrase)
			);
		case CredentialKind::sshMemory:
			return git_credential_ssh_key_memory_new(
				out,
				require(credential.username, "username"),
				optional(credential.publicKey),
				require(credential.privateKey, "privateKey"),
				optional(credential.passphrase)
			);
		case CredentialKind::username:
			return git_credential_username_new(out, require(credential.username, "username"));
		case CredentialKind::systemDefault: return git_credential_default_new(out);
	}

	return GIT_PASSTHROUGH;
}

int RemoteCallbacks::credentials(
	git_credential **out,
	const char *url,
	const char *username,
	unsigned int allowed,
	void *payload
) {
	RemoteCallbacks *self = static_cast<RemoteCallbacks *>(payload);
	return self->guard([&] { return self->createCredential(out, url, username, allowed); });
}

int RemoteCallbacks::transferProgress(const git_indexer_progress *progress, void *payload) {
	RemoteCallbacks *self = static_cast<RemoteCallbacks *>(payload);

	return self->guard([&] {
		Object data = Object::New(self->env);
		data.Set("totalObjects", progress->total_objects);
		data.Set("indexedObjects", progress->indexed_objects);
		data.Set("receivedObjects", progress->received_objects);
		data.Set("localObjects", progress->local_objects);
		data.Set("totalDeltas", progress->total_deltas);
		data.Set("indexedDeltas", progress->indexed_deltas);
		data.Set("receivedBytes", static_cast<double>(progress->received_bytes));

		self->onProgress->Call({data});
		return 0;
	});
}

int RemoteCallbacks::sidebandProgress(const char *text, int length, void *payload) {
	RemoteCallbacks *self = static_cast<RemoteCallbacks *>(payload);

	return self->guard([&] {
		self->onSidebandProgress->Call({String::New(self->env, text, static_cast<std::size_t>(length))});
		return 0;
	});
}

int RemoteCallbacks::pushUpdateReference(const char *name, const char *status, void *payload) {
	RemoteCallbacks *self = static_cast<RemoteCallbacks *>(payload);

	if (status)
		self->rejections.push_back(std::string(name) + " (" + status + ")");

	return 0;
}
