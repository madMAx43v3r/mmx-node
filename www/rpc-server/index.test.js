const test = require('node:test');
const assert = require('node:assert/strict');
const http = require('node:http');
const fs = require('node:fs');
const os = require('node:os');
const path = require('node:path');
const { spawn } = require('node:child_process');
const { once } = require('node:events');
const { setTimeout: delay } = require('node:timers/promises');
const { Readable } = require('node:stream');

test('a syncing RPC drops its own alias and forwards only ordinary traffic', async t => {
	const local = http.createServer((req, res) => res.writeHead(503).end(req.url));
	const peer = http.createServer((req, res) => {
		if(req.headers.host !== 'rpc.example.org') return res.writeHead(421).end();
		res.setHeader('x-received-hop', req.headers['x-hop-count'] || 'none');
		if(req.method !== 'POST') return res.end(req.url);
		res.setHeader('Set-Cookie', 'session=test');
		res.setHeader('Access-Control-Allow-Origin', 'https://peer.example');
		let bytes = 0;
		req.on('data', chunk => bytes += chunk.length);
		req.on('end', () => res.end(JSON.stringify({bytes, headers: req.headers})));
	});
	for(const server of [local, peer]) {
		server.listen(server === local ? 11380 : 0, '127.0.0.1');
		await once(server, 'listening');
		t.after(() => server.close());
	}
	const root = 'http://127.0.0.1:8081';
	const remote = `http://127.0.0.1:${peer.address().port}`;
	const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'mmx-rpc-'));
	t.after(() => fs.rmSync(dir, {recursive: true}));
	const file = path.join(dir, 'remotes.json');
	const gateway = {url: remote, host: 'rpc.example.org'};
	fs.writeFileSync(file, JSON.stringify([root, {...gateway, url: remote + '/'}, gateway]));
	const proxy = spawn(process.execPath, [require.resolve('./index.js')], {
		env: {RPC_REMOTES: file, NODE_PATH: process.env.NODE_PATH},
		stdio: ['ignore', 'ignore', 'inherit']
	});
	t.after(() => proxy.kill());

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
});
