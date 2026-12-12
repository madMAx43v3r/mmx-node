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
  services.mmx-node = {
    serverProfile = true;
    extraConfigDirectories = [ "${settingsDirectory}" ];
  };

  networking.firewall.allowedTCPPorts = [ 80 ];
  systemd.services.nginx.serviceConfig.LimitNOFILE = 65536;

  services.nginx = {
    enable = true;
    commonHttpConfig = ''
      map $request_method $mmx_allow_methods {
        default "";
        OPTIONS "GET, HEAD, POST, OPTIONS";
      }
      map $request_method $mmx_allow_headers {
        default "";
        OPTIONS "Content-Type";
      }
      upstream mmx_wapi {
        zone mmx_wapi 64k;
        server 127.0.0.1:${toString rpcPort} max_conns=200;
        # Below MMX's 30 s idle cut, so NGINX never reuses a connection MMX is closing.
        keepalive_timeout 20s;
      }
    '';

    virtualHosts.mmx-rpc = {
      default = true;
      listen = [
        {
          addr = "0.0.0.0";
          port = 80;
        }
      ];

      extraConfig = ''
        access_log off;
        server_tokens off;
        client_max_body_size 16m;
        client_header_timeout 5s;
        client_body_timeout 15s;
        keepalive_timeout 15s;
        send_timeout 15s;

        add_header Access-Control-Allow-Origin "*" always;
        add_header Access-Control-Allow-Methods $mmx_allow_methods always;
        add_header Access-Control-Allow-Headers $mmx_allow_headers always;
      '';

      locations = {
        "/" = {
          proxyPass = "http://mmx_wapi/wapi/";
          recommendedProxySettings = false;
          extraConfig = ''
            proxy_connect_timeout 5s;
            proxy_read_timeout 15s;
            proxy_send_timeout 15s;
            proxy_buffering off;

            proxy_set_header Authorization "";
            proxy_set_header Cookie "";
            proxy_set_header Proxy-Authorization "";
            proxy_set_header X-API-Token "";
            proxy_set_header X-Forwarded-For $remote_addr;
            proxy_set_header X-Forwarded-Proto http;
            proxy_hide_header Set-Cookie;
            proxy_hide_header Access-Control-Allow-Origin;

            if ($request_method = OPTIONS) { return 204; }
          '';
        };
        "= /wapi".return = "404";
        "/wapi/".return = "404";
      };
    };
  };
}
