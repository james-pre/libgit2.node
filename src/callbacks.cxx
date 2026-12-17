#include "callbacks.hxx"

#include "js-data.hxx"

#include <git2/sys/errors.h>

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

static FunctionReference persist(const std::optional<Function> &function) {
	return function ? Persistent(*function) : FunctionReference();
}

RemoteCallbacks::RemoteCallbacks(
	const Env &env,
	const std::optional<Function> &onCredentials,
	const std::optional<Function> &onProgress,
	const std::optional<Function> &onSidebandProgress
)
	: onCredentials(persist(onCredentials)), onProgress(persist(onProgress)),
	  onSidebandProgress(persist(onSidebandProgress)) {
	if (onCredentials || onProgress || onSidebandProgress)
		bridge = Bridge::New(env, "libgit2.node remote callbacks", 0, 1, this);
}

void RemoteCallbacks::runCall(Napi::Env env, Function, RemoteCallbacks *, Call *call) {
	if (env)
		call->function(env);

	if (call->completion) {
		std::lock_guard lock(call->completion->mutex);
		call->completion->done = true;
		call->completion->condition.notify_one();
	}

	delete call;
}

bool RemoteCallbacks::callBlocking(std::function<void(Napi::Env)> function) {
	if (!bridge)
		return false;

	Completion completion;
	Call *call = new Call{std::move(function), &completion};

	if (bridge->BlockingCall(call) != napi_ok) {
		delete call;
		return false;
	}

	std::unique_lock lock(completion.mutex);
	completion.condition.wait(lock, [&] { return completion.done; });
	return true;
}

void RemoteCallbacks::callNonBlocking(std::function<void(Napi::Env)> function) {
	if (!bridge)
		return;

	Call *call = new Call{std::move(function), nullptr};

	if (bridge->NonBlockingCall(call) != napi_ok)
		delete call;
}

void RemoteCallbacks::guard(const Napi::Env &env, const std::function<void()> &callback) {
	if (failed)
		return;

	HandleScope scope(env);

	try {
		callback();
		return;
	} catch (const Error &error) {
		thrown = Reference<Value>::New(error.Value(), 1);
	} catch (const std::exception &error) {
		thrown = Reference<Value>::New(Error::New(env, error.what()).Value(), 1);
	}

	failed = true;
}

void RemoteCallbacks::expect(Expectations expectations) {
	this->expectations = std::move(expectations);
}

void RemoteCallbacks::apply(git_remote_callbacks &callbacks) {
	callbacks.payload = this;
	callbacks.push_update_reference = pushUpdateReference;

	if (!expectations.empty())
		callbacks.push_negotiation = pushNegotiation;

	if (!onCredentials.IsEmpty())
		callbacks.credentials = credentials;

	if (!onProgress.IsEmpty())
		callbacks.transfer_progress = transferProgress;

	if (!onSidebandProgress.IsEmpty())
		callbacks.sideband_progress = sidebandProgress;
}

void RemoteCallbacks::flush() {
	callBlocking([](Napi::Env) {});
}

void RemoteCallbacks::release() {
	if (!bridge)
		return;

	bridge->Release();
	bridge.reset();
}

void RemoteCallbacks::rethrow() {
	if (thrown)
		throw Error(thrown->Env(), thrown->Value());
}

void RemoteCallbacks::checkRejections(const Env &env) {
	if (rejections.empty())
		return;

	std::string message = "Rejected";
	Array list = Array::New(env, rejections.size());

	for (std::size_t i = 0; i < rejections.size(); i++) {
		message += (i ? ", " : " ") + rejections[i].reference + " (" + rejections[i].reason + ")";

		Object rejection = Object::New(env);
		rejection.Set("reference", rejections[i].reference);
		rejection.Set("reason", rejections[i].reason);
		list.Set(i, rejection);
	}

	Error error = Error::New(env, message);
	error.Set("rejections", list);
	throw error;
}

int RemoteCallbacks::createCredential(
	const Napi::Env &env,
	git_credential **out,
	const std::string &url,
	const std::optional<std::string> &username,
	unsigned int allowed
) {
	Array allowedTypes = Array::New(env);

	for (const auto &entry : CredentialTypes) {
		if (allowed & entry.type)
			allowedTypes.Set(allowedTypes.Length(), String::New(env, std::string(entry.name)));
	}

	Value returned = onCredentials.Call(
		{String::New(env, url), username ? Value(String::New(env, *username)) : env.Null(), allowedTypes}
	);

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

	if (self->failed)
		return GIT_EUSER;

	std::string urlCopy = url;
	std::optional<std::string> usernameCopy = username ? std::optional<std::string>(username) : std::nullopt;
	git_credential *credential = nullptr;
	int result = GIT_EUSER;

	bool ran = self->callBlocking([&](Napi::Env env) {
		self->guard(env, [&] {
			result = self->createCredential(env, &credential, urlCopy, usernameCopy, allowed);

			if (result < 0 && result != GIT_PASSTHROUGH)
				self->credentialFailure = captureFailure(result);
		});
	});

	if (!ran || self->failed)
		return GIT_EUSER;

	if (result < 0 && self->credentialFailure)
		git_error_set_str(self->credentialFailure->errorClass, self->credentialFailure->message.c_str());

	if (result == 0)
		*out = credential;

	return result;
}

int RemoteCallbacks::transferProgress(const git_indexer_progress *progress, void *payload) {
	RemoteCallbacks *self = static_cast<RemoteCallbacks *>(payload);

	if (self->failed)
		return GIT_EUSER;

	git_indexer_progress copy = *progress;

	self->callNonBlocking([self, copy](Napi::Env env) {
		self->guard(env, [&] {
			Object data = Object::New(env);
			data.Set("totalObjects", copy.total_objects);
			data.Set("indexedObjects", copy.indexed_objects);
			data.Set("receivedObjects", copy.received_objects);
			data.Set("localObjects", copy.local_objects);
			data.Set("totalDeltas", copy.total_deltas);
			data.Set("indexedDeltas", copy.indexed_deltas);
			data.Set("receivedBytes", static_cast<double>(copy.received_bytes));

			self->onProgress.Call({data});
		});
	});

	return 0;
}

int RemoteCallbacks::sidebandProgress(const char *text, int length, void *payload) {
	RemoteCallbacks *self = static_cast<RemoteCallbacks *>(payload);

	if (self->failed)
		return GIT_EUSER;

	std::string copy(text, static_cast<std::size_t>(length));

	self->callNonBlocking([self, copy](Napi::Env env) {
		self->guard(env, [&] { self->onSidebandProgress.Call({String::New(env, copy)}); });
	});

	return 0;
}

int RemoteCallbacks::pushUpdateReference(const char *name, const char *status, void *payload) {
	RemoteCallbacks *self = static_cast<RemoteCallbacks *>(payload);

	if (status)
		self->rejections.push_back({name, status});

	return 0;
}

int RemoteCallbacks::pushNegotiation(const git_push_update **updates, std::size_t length, void *payload) {
	RemoteCallbacks *self = static_cast<RemoteCallbacks *>(payload);

	for (std::size_t i = 0; i < length; i++) {
		auto expected = self->expectations.find(updates[i]->dst_refname);

		if (expected != self->expectations.end() && !git_oid_equal(&expected->second, &updates[i]->src))
			self->rejections.push_back({expected->first, "stale info"});
	}

	return self->rejections.empty() ? 0 : GIT_EUSER;
}
