
## Install

Install Node.js and follow the [systemd setup](../../scripts/systemd/README.md)
to run the node and RPC proxy as services. The node service includes
`-c config/server/`. Set `remotes.json` to an array of remote RPC URLs, or `[]`
to use only the local node.

## Load balancing

The local node at `http://127.0.0.1:11380/wapi` is always the first backend.
Set `RPC_REMOTES` to an absolute JSON file path to override `remotes.json`.
The [public-rpc flake](../../nix/README.md#share-one-rpc-list-across-hosts)
uses this to share one list across hosts. The proxy drops URLs that return
its own `x-mmx-rpc-id` on a health check.
Add other public RPC roots to `remotes.json`, without a `/wapi` suffix. The
proxy selects a healthy backend using its recent request load and measured
latency. This normally prefers the local node; it is not an equal round-robin
split. Health checks run every three seconds and explicitly query each remote's
local node using `x-health-check: true`.

Each remote has one keep-alive pool shared by forwarded requests and health
checks, capped at 10 connections to respect GhostRack's proxy limit. Extra
requests wait for a connection. Pools grow on demand and retire idle sockets
after 4 seconds, ahead of the gateway's 5-second idle cutoff. The 3-second
checks keep one connection warm. The separate local MMX pool allows 200
connections and retires them after 20 idle seconds, below MMX's 30-second cutoff.

By default, forwarded requests use the selected backend's hostname. For a
gateway that expects a different public name, use an entry such as
`{"url":"https://gateway.example.org","host":"rpc.example.org"}`. The proxy
connects to the URL but uses `host` for HTTP and TLS certificate verification.

### Custom HTTP ports

Targets are complete URLs. Include `:port` to select a custom HTTP port, for
example `http://80.47.12.16:8080`. Omitting the port uses HTTP port 80.
The URL's port is used for both health checks and forwarded requests.

To bypass an HTTP ingress proxy, the target must also resolve to the node's
own public address. `eu1.rpc.mmx.network` and `th1.rpc.mmx.network` currently
resolve to Gigahost ingress addresses, so their peer targets use the VM public
IPs with port 8080. Dualv4 retains `http://th2.rpc.mmx.network` on port 80
because its WireGuard gateway routes that hostname to its local Caddy.

The three RPC endpoints each use their local node and both peers. The deployed
configuration for `mmx-node-eu1` is:

```json
["http://64.176.84.253:8080", "http://th2.rpc.mmx.network"]
```

For `mmx-node-th1`:

```json
["http://80.47.12.16:8080", "http://th2.rpc.mmx.network"]
```

For `dualv4`, served as `http://th2.rpc.mmx.network`:

```json
["http://80.47.12.16:8080", "http://64.176.84.253:8080"]
```

The configuration is `/opt/mmx-rpc/remotes.json` on the VMs and
`/home/mad/mmx-node/www/rpc-server/remotes.json` on dualv4. Restart
`mmx-rpc.service` after changing it. The MMX node service does not need a
restart. Check `/server/status` for all three backends and `/node/info` for readiness:

```sh
curl --fail http://eu1.rpc.mmx.network/server/status
curl --fail http://th1.rpc.mmx.network/server/status
curl --fail http://th2.rpc.mmx.network/server/status
curl --fail -H 'x-health-check: true' http://eu1.rpc.mmx.network/node/info
curl --fail -H 'x-health-check: true' http://th1.rpc.mmx.network/node/info
curl --fail -H 'x-health-check: true' http://th2.rpc.mmx.network/node/info
```

### HTTPS

For shared public RPC nodes, use the repeatable
[HAProxy/Caddy frontend deployment](../../scripts/systemd/rpc-front/README.md).
It adds public connection/request limits, keeps Caddy TLS termination on
loopback, and automates each node's independent certificate renewal.

Caddy terminates HTTPS for `rpc.mmx.network` and forwards requests to this proxy
on `127.0.0.1:8081`. The systemd setup includes a Caddyfile. The proxy's bind
address and port can be overridden with `RPC_HOST` and `RPC_PORT`.
