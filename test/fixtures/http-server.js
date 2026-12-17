// Serves the repositories in the directory given as the first argument over smart HTTP with `git http-backend`, requiring the optional `username:password` second argument, and prints the port once listening.
import { spawn } from 'node:child_process';
import { createServer } from 'node:http';

const [root, credentials] = process.argv.slice(2);
const authorization = credentials ? 'Basic ' + Buffer.from(credentials).toString('base64') : null;

const server = createServer((request, response) => {
	if (authorization && request.headers.authorization !== authorization) {
		response.writeHead(401, { 'WWW-Authenticate': 'Basic realm="test"' }).end();
		return;
	}

	const url = new URL(request.url, 'http://localhost');

	const environment = {
		...process.env,
		GIT_PROJECT_ROOT: root,
		GIT_HTTP_EXPORT_ALL: '1',
		GIT_CONFIG_GLOBAL: '/dev/null',
		GIT_CONFIG_NOSYSTEM: '1',
		PATH_INFO: decodeURIComponent(url.pathname),
		QUERY_STRING: url.search.slice(1),
		REQUEST_METHOD: request.method,
		CONTENT_TYPE: request.headers['content-type'] ?? '',
		REMOTE_USER: 'test',
		REMOTE_ADDR: '127.0.0.1',
	};

	if (request.headers['content-length']) environment.CONTENT_LENGTH = request.headers['content-length'];
	if (request.headers['content-encoding']) environment.HTTP_CONTENT_ENCODING = request.headers['content-encoding'];
	if (request.headers['git-protocol']) environment.GIT_PROTOCOL = request.headers['git-protocol'];

	const backend = spawn('git', ['http-backend'], { env: environment, stdio: ['pipe', 'pipe', 'ignore'] });
	request.pipe(backend.stdin);

	let head = Buffer.alloc(0);
	let started = false;

	backend.stdout.on('data', chunk => {
		if (started) {
			response.write(chunk);
			return;
		}

		head = Buffer.concat([head, chunk]);
		const end = head.indexOf('\r\n\r\n');
		if (end == -1) return;

		let status = 200;
		const headers = {};

		for (const line of head.subarray(0, end).toString().split('\r\n')) {
			const separator = line.indexOf(':');
			const name = line.slice(0, separator).trim();
			const value = line.slice(separator + 1).trim();

			if (name.toLowerCase() == 'status') status = parseInt(value);
			else headers[name] = value;
		}

		response.writeHead(status, headers);
		response.write(head.subarray(end + 4));
		started = true;
	});

	backend.stdout.on('end', () => response.end());
});

server.listen(0, '127.0.0.1', () => console.log(server.address().port));
