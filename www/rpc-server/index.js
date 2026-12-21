
const max_retry = 1;
const latency_gain = 0.5;
const load_balance_tick = 500;		// [ms]
const check_interval_ms = 10 * 1000;
const error_timeout_ms = 3 * check_interval_ms;

const express = require('express');
const axios = require("axios");
const http = require('http');
const { Readable } = require('node:stream');
const { posix } = require('node:path');
const max_body = 16 * 1024 * 1024;

const listen_host = process.env.RPC_HOST || '127.0.0.1';
const listen_port = Number(process.env.RPC_PORT || 8081);

const instance_id = require('node:crypto').randomUUID();
const remotes = require(process.env.RPC_REMOTES || './remotes.json');

const targets = new Map([['http://127.0.0.1:11380/wapi', undefined]]);
for(const remote of remotes) {
	const {url, host} = typeof remote === 'string' ? {url: remote} : remote;
	targets.set(url.replace(/\/$/, ''), host);
}

console.log("Targets:", targets);

var servers = [];
for(const [url, host] of targets) {
	servers.push({url, host, count: 0, pending: 0, errors: 0, latency: 1000, timeout: 0, last_request: 0});
}
servers[0].latency = 0;
// Don't forward to an unprobed URL: it might point back to this proxy.
for(const server of servers.slice(1)) {
	server.timeout = Date.now() + error_timeout_ms;
}

var http_proxy = require('http-proxy');
var proxy = http_proxy.createProxyServer({proxyTimeout: 15000});

proxy.on('proxyReq', function(upstream, req, res) {
	if(upstream.socket.connecting) {
		const timer = setTimeout(() => upstream.destroy(new Error('Connect timeout')), 5000);
		upstream.socket.once('connect', () => clearTimeout(timer));
		upstream.once('close', () => clearTimeout(timer));
	}
	res.once('close', () => upstream.destroy());
});

proxy.on('proxyRes', function(upstream) {
	delete upstream.headers['set-cookie'];
	delete upstream.headers['access-control-allow-origin'];
	delete upstream.headers['x-mmx-rpc-id'];
});

var app = express();
app.disable('x-powered-by');
app.disable('query parser');
let active = 0;
const read_chunked = express.raw({type: () => true, limit: max_body, inflate: false});

app.use(function(req, res, next) {
	res.setHeader('Access-Control-Allow-Origin', '*');
	let path;
	try {
		path = decodeURIComponent(req.path);
	} catch {
		return res.sendStatus(400);
	}
	if(!req.url.startsWith('/') || path.includes('\\') || path.includes('\0') || path.split('/').includes('..')) {
		return res.sendStatus(400);
	}
	path = posix.normalize(path);
	if(path === '/wapi' || path.startsWith('/wapi/')) return res.sendStatus(404);
	if(req.method === 'OPTIONS') {
		res.setHeader('Access-Control-Allow-Methods', 'GET, HEAD, POST, OPTIONS');
		res.setHeader('Access-Control-Allow-Headers', 'Content-Type');
		return res.status(204).end();
	}
	if(Number(req.headers['content-length']) > max_body) return res.sendStatus(413);
	if(active >= 200) return res.sendStatus(503);
	active++;
	res.once('close', () => active--);
	for(const header of ['authorization', 'cookie', 'proxy-authorization', 'x-api-token', 'expect', 'upgrade']) {
		delete req.headers[header];
	}
	req.headers['x-forwarded-for'] = req.socket.remoteAddress;
	req.headers['x-forwarded-proto'] = 'http';
	// Stream known lengths. Check chunked uploads before sending any bytes to MMX.
	if(!req.headers['transfer-encoding']) return next();
	read_chunked(req, res, err => {
		if(err) return res.sendStatus(err.status || 400);
		delete req.headers['transfer-encoding'];
		req.headers['content-length'] = String(req.body.length);
		next();
	});
});

app.use(function(req, res)
{
	const hop_count = Number(req.get('x-hop-count') || 0);
	const is_health_check = req.get('x-health-check');
	
	if(req.url == "/server/status") {
		res.send(JSON.stringify(servers, null, 4) + '\n');
		return;
	}
	const time_begin = Date.now();
	
	var server = servers[0];
	if(is_health_check) {
		res.setHeader('x-mmx-rpc-id', instance_id);
		res.setHeader('Cache-Control', 'no-store');
	} else {
		if(hop_count >= 0 && hop_count <= max_retry) {
			var is_fallback = server.timeout > time_begin;
			for(const entry of servers) {
				if(time_begin > entry.timeout) {
					if((entry.pending + 1) * entry.latency < (server.pending + 1) * server.latency || is_fallback) {
						is_fallback = false;
						server = entry;
					}
				}
			}
		}
		server.count++;
		server.pending++;
		server.last_request = time_begin;
	}
	
	res.on('finish', function() {
		const now = Date.now();
		if(res.statusCode >= 500) {
			server.errors++;
			server.timeout = now + error_timeout_ms;
		}
    });
    
	// Node's HTTPS agent uses the outgoing Host header for TLS SNI as well.
	if(server.host) req.headers.host = server.host;
	proxy.web(req, res, {
		target: server.url,
		buffer: req.body && Readable.from(req.body),
		changeOrigin: !server.host,
		headers: {'x-hop-count': (hop_count > 0 ? hop_count + 1 : 1)}
	}, function() {
		if(res.headersSent) return res.destroy();
		res.sendStatus(502);
	});
});

function health_check() {
	for(const server of servers) {
		const time_begin = Date.now();
		axios.get(server.url + '/node/info', {
			headers: {'x-health-check': true, host: server.host},
			timeout: 5000,
			maxRedirects: 0,
			validateStatus: () => true
		})
			.then((res) => {
				if(server !== servers[0] && res.headers['x-mmx-rpc-id'] === instance_id) {
					console.log('Skipping local RPC alias:', server.url);
					servers = servers.filter(entry => entry !== server);
					return;
				}
				server.timeout = res.status === 200 ? 0 : Date.now() + error_timeout_ms;
				const latency = Date.now() - time_begin;
				server.latency = parseInt(server.latency * (1 - latency_gain) + latency * latency_gain);
				console.log('CHECK ' + server.url + ' => status ' + res.status + ', height ' + res.data?.height + ', latency ' + latency + ' ms');
			}).catch((err) => {
				server.timeout = Date.now() + error_timeout_ms;
				console.log('CHECK ' + server.url + ' failed with: ' + err.code);
			});
	}
}

function reset_pending() {
	for(const server of servers) {
		server.pending = 0;
	}
}

const listener = http.createServer({
	headersTimeout: 5000,
	requestTimeout: 15000,
	connectionsCheckingInterval: 1000,
	keepAliveTimeout: 15000
}, app);
listener.setTimeout(15000);
listener.listen(listen_port, listen_host, () => {
	console.log(`Listening on http://${listen_host}:${listen_port} ...`);
	health_check();
	setInterval(health_check, check_interval_ms);
	setInterval(reset_pending, load_balance_tick);
});
