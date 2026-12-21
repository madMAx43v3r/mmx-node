{ lib, pkgs, ... }:
let
  rpcPort = 11380;
  serverSettings = {
    "allow_remote" = false;
    "wallet" = false;
    "farmer" = false;
    "harvester" = false;
    "timelord" = false;
    "remote_compute" = false;
    "cuda.json".enable = false;
    "opencl.json".enable = false;
    "Node.json" = {
      num_api_threads = 8;
      num_db_threads = 2;
      num_threads = 4;
    };
    "Router.json" = {
      max_connections = 32;
      num_peers_out = 8;
      open_port = false;
    };
    "HttpServer.json" = {
      host = "127.0.0.1";
      port = rpcPort;
      default_access = "NETWORK";
      allow_anon_login = false;
      token_map = { };
    };
  };

  settingsDirectory = pkgs.runCommand "mmx-rpc-settings" { } (
    ''
      mkdir -p "$out"
    ''
    + lib.concatStringsSep "\n" (
      lib.mapAttrsToList (
        name: value: "printf '%s\\n' ${lib.escapeShellArg (builtins.toJSON value)} > \"$out/${name}\""
      ) serverSettings
    )
  );
in
{
  imports = [ ./rpc-balancer.nix ];

  services.mmx-node = {
    serverProfile = true;
    extraConfigDirectories = [ "${settingsDirectory}" ];
  };

  networking.firewall.allowedTCPPorts = [ 80 ];
}
