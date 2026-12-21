const test = require('node:test');
const assert = require('node:assert/strict');
const http = require('node:http');
const https = require('node:https');
const fs = require('node:fs');
const os = require('node:os');
const path = require('node:path');
const { spawn, execFileSync } = require('node:child_process');
const { once } = require('node:events');
const { setTimeout: delay } = require('node:timers/promises');
const { Readable } = require('node:stream');

test('RPC forwarding shares a capped HTTPS pool and preserves local-only routing', async t => {
	const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'mmx-rpc-'));
	t.after(() => fs.rmSync(dir, {recursive: true}));
	const key = path.join(dir, 'key.pem');
	const cert = path.join(dir, 'cert.pem');
	execFileSync('openssl', ['req', '-x509', '-newkey', 'rsa:2048', '-nodes',
		'-keyout', key, '-out', cert, '-days', '1', '-subj', '/CN=rpc.example.org',
		'-addext', 'subjectAltName=DNS:rpc.example.org'], {stdio: 'ignore'});
	const local = http.createServer((req, res) => res.writeHead(503).end(req.url));
	let connections = 0;
	let open = 0;
	let peak = 0;
	let checks = 0;
	let blocked = true;
	const held = [];
	const peer = https.createServer({key: fs.readFileSync(key), cert: fs.readFileSync(cert)}, (req, res) => {
		assert.equal(req.socket.servername, 'rpc.example.org');
		if(req.headers.host !== 'rpc.example.org') return res.writeHead(421).end();
		// Omit a timeout hint so the pool must enforce its own idle retirement.
		res.setHeader('Keep-Alive', 'max=1000');
		if(req.headers['x-health-check']) checks++;
		if(req.url === '/pool' && blocked) return held.push(res);
		res.setHeader('x-received-hop', req.headers['x-hop-count'] || 'none');
		if(req.method !== 'POST') return res.end(req.url);
		res.setHeader('Set-Cookie', 'session=test');
		res.setHeader('Access-Control-Allow-Origin', 'https://peer.example');
		let bytes = 0;
		req.on('data', chunk => bytes += chunk.length);
		req.on('end', () => res.end(JSON.stringify({bytes, headers: req.headers})));
	});
	peer.keepAliveTimeout = 5000;
	peer.on('secureConnection', socket => {
		connections++;
		peak = Math.max(peak, ++open);
		socket.once('close', () => open--);
	});
	for(const server of [local, peer]) {
		server.listen(server === local ? 11380 : 0, '127.0.0.1');
		await once(server, 'listening');
		t.after(() => {
			server.close();
			server.closeAllConnections();
		});
	}
	const root = 'http://127.0.0.1:8081';
	const remote = `https://127.0.0.1:${peer.address().port}`;
	const file = path.join(dir, 'remotes.json');
	const gateway = {url: remote, host: 'rpc.example.org'};
	fs.writeFileSync(file, JSON.stringify([root, {...gateway, url: remote + '/'}, gateway]));
	const proxy = spawn(process.execPath, [require.resolve('./index.js')], {
		env: {RPC_REMOTES: file, NODE_PATH: process.env.NODE_PATH, NODE_EXTRA_CA_CERTS: cert},
		stdio: ['ignore', 'ignore', 'inherit']
	});
	t.after(async () => {
		proxy.kill();
		await once(proxy, 'exit');
	});

	let status;
	for(let i = 0; i < 100; ++i) {
		await delay(50);
		assert.equal(proxy.exitCode, null);
		const response = await fetch(root + '/server/status').catch(() => null);
		if(!response) continue;
		status = await response.json();
		if(status.length === 2 && status[1].timeout === 0) break;
	}
	assert.deepEqual(status.map(s => s.url), ['http://127.0.0.1:11380/wapi', remote]);
	const check = await fetch(root + '/node/info', {headers: {'x-health-check': 'true'}});
	assert.equal(check.status, 503);
	assert.equal(await check.text(), '/wapi/node/info');
	const response = await fetch(root + '/node/info?height=42');
	assert.equal(response.status, 200);
	assert.equal(response.headers.get('x-received-hop'), '1');
	assert.equal(await response.text(), '/node/info?height=42');
	const retry = await fetch(root + '/node/info', {headers: {'x-hop-count': '1'}});
	assert.equal(retry.headers.get('x-received-hop'), '2');
	const last = await fetch(root + '/node/info', {headers: {'x-hop-count': '2'}});
	assert.equal(last.status, 503);
	assert.equal(await last.text(), '/wapi/node/info');

	for(const url of ['/wapi', '/wapi/node/info', '/%77api%2Fnode/info']) {
		assert.equal((await fetch(root + url)).status, 404);
	}
	const preflight = await fetch(root + '/node/info', {method: 'OPTIONS'});
	assert.equal(preflight.status, 204);
	assert.equal(preflight.headers.get('access-control-allow-headers'), 'Content-Type');
	assert.equal(preflight.headers.get('access-control-allow-methods'), 'GET, HEAD, POST, OPTIONS');

	const credentials = ['authorization', 'cookie', 'proxy-authorization', 'x-api-token'];
	const headers = Object.fromEntries(credentials.map(name => [name, 'test']));
	const post = body => fetch(root + '/node/test', {method: 'POST', headers, body, duplex: 'half'});
	const limit = 16 * 1024 * 1024;
	for(const body of [Buffer.alloc(limit), Readable.from(['a', 'bc'])]) {
		const result = await post(body);
		assert.equal(result.status, 200);
		assert.equal(result.headers.get('access-control-allow-origin'), '*');
		assert.equal(result.headers.get('set-cookie'), null);
		const received = await result.json();
		assert.equal(received.bytes, Buffer.isBuffer(body) ? limit : 3);
		for(const name of credentials) assert.equal(received.headers[name], undefined);
	}
	assert.equal((await post(Buffer.alloc(limit + 1))).status, 413);
	assert.equal((await post(Readable.from([Buffer.alloc(limit), 'x']))).status, 413);
	assert.equal(connections, 1, 'health checks and successful forwards share a connection');

	const initialChecks = checks;
	for(let i = 0; i < 100 && checks === initialChecks; ++i) await delay(50);
	assert(checks > initialChecks, 'the next periodic health check completed');
	assert.equal(connections, 1, '3 second probes reuse the connection within a 5 second idle cutoff');

	const responses = Promise.all(Array.from({length: 25}, async () => {
		const result = await fetch(root + '/pool', {headers: {connection: 'close'}});
		return {status: result.status, body: await result.text()};
	}));
	responses.catch(() => {});
	for(let i = 0; i < 100 && held.length < 10; ++i) await delay(20);
	assert.equal(held.length, 10);
	const busyChecks = checks;
	await delay(3500);
	assert.equal(held.length, 10, 'excess forwards wait for a pool slot');
	assert.equal(checks, busyChecks, 'the health check also waits for a pool slot');
	assert.equal(peak, 10, 'health checks cannot open an eleventh connection');
	blocked = false;
	for(const response of held) response.end('/pool');
	assert.deepEqual(await responses, Array.from({length: 25}, () => ({status: 200, body: '/pool'})));
	for(let i = 0; i < 100 && checks === busyChecks; ++i) await delay(20);
	assert(checks > busyChecks, 'the queued health check completed');
	assert.equal(connections, 10, 'downstream Connection: close does not disable upstream pooling');
	await delay(4500);
	assert.equal(open, 1, 'burst sockets retire before the peer idle cutoff');
	assert.equal(connections, 10, '3 second probes keep one pooled socket warm');
});
