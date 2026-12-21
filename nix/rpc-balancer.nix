{ config, lib, pkgs, ... }:
let
  modules = pkgs.importNpmLock.buildNodeModules {
    npmRoot = ../www/rpc-server;
    inherit (pkgs) nodejs;
  };
  remotes = config.services.mmx-node.rpcRemotes;
  rpcUrl = lib.types.strMatching "https://[^/?#@[:space:]]+/?";
  gateway = lib.types.submodule {
    options = {
      url = lib.mkOption { type = rpcUrl; };
      host = lib.mkOption { type = lib.types.strMatching "[a-zA-Z0-9.-]+"; };
    };
  };
in
{
  options.services.mmx-node.rpcRemotes = lib.mkOption {
    type = lib.types.listOf (lib.types.either rpcUrl gateway);
    default = lib.importJSON ./rpc-remotes.json;
    description = "HTTPS RPC roots, optionally including this host, with an optional gateway hostname override.";
  };

  config.systemd.services.mmx-rpc = {
    description = "MMX public RPC load balancer";
    wantedBy = [ "multi-user.target" ];
    after = [ "network-online.target" "mmx-node.service" ];
    environment = {
      NODE_PATH = "${modules}/node_modules";
      RPC_HOST = "0.0.0.0";
      RPC_PORT = "80";
      RPC_REMOTES = "${pkgs.writeText "remotes.json" (builtins.toJSON remotes)}";
    };
    serviceConfig = {
      ExecStart = "${pkgs.nodejs}/bin/node ${../www/rpc-server/index.js}";
      DynamicUser = true;
      AmbientCapabilities = [ "CAP_NET_BIND_SERVICE" ];
      CapabilityBoundingSet = [ "CAP_NET_BIND_SERVICE" ];
      Restart = "always";
      RestartSec = 2;
      LimitNOFILE = 65536;
      ProtectHome = true;
    };
  };
}
