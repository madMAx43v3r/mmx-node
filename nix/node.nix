{
  config,
  lib,
  pkgs,
  ...
}:
let
  cfg = config.services.mmx-node;
  stateDir = "/var/lib/mmx";
  localDir = "${stateDir}/config/local";
  configDirectories = [
    "config/node/"
  ]
  ++ lib.optional cfg.serverProfile "config/server/"
  ++ [ "${localDir}/" ]
  ++ map (dir: "${dir}/") cfg.extraConfigDirectories;

  startNode = pkgs.writeShellScript "start-mmx-node" ''
    set -e

    # Recover if the first start generated a password before vnxpasswd completed.
    if [ -s "${localDir}/passwd" ] && [ ! -s "${localDir}/vnx/authentication/passwd" ]; then
      vnxpasswd -c config/default/ "${localDir}/" -u mmx-admin -p "$(cat "${localDir}/passwd")"
    fi

    source ./activate.sh >/dev/null
    set -e
    # Defaults copied from the Nix store must remain writable by the node.
    chmod -R u+rwX "${localDir}"
    exec mmx_node -c "config/$NETWORK/" ${lib.escapeShellArgs configDirectories}
  '';
in
{
  options.services.mmx-node = {
    enable = lib.mkEnableOption "the C++ MMX node";

    package = lib.mkOption {
      type = lib.types.package;
      description = "The MMX node package.";
    };

    serverProfile = lib.mkEnableOption "the upstream config/server/ profile";

    extraConfigDirectories = lib.mkOption {
      type = lib.types.listOf lib.types.str;
      default = [ ];
      description = "Configuration directories loaded after the node's local configuration.";
    };
  };

  config = lib.mkIf cfg.enable {
    environment.systemPackages = [ cfg.package ];

    users.groups.mmx = { };
    users.users.mmx = {
      isSystemUser = true;
      group = "mmx";
      home = stateDir;
    };

    systemd.services.mmx-node = {
      description = "MMX C++ node";
      wantedBy = [ "multi-user.target" ];
      wants = [ "network-online.target" ];
      after = [ "network-online.target" ];
      path = [
        cfg.package
        pkgs.coreutils
      ];
      environment.MMX_HOME = "${stateDir}/";

      serviceConfig = {
        User = "mmx";
        Group = "mmx";
        WorkingDirectory = "${cfg.package}/share/mmx-node";
        StateDirectory = "mmx";
        StateDirectoryMode = "0700";
        ExecStart = startNode;
        Restart = "on-failure";
        RestartSec = 10;
        TimeoutStopSec = 300;
        LimitNOFILE = 65536;
        UMask = "0077";
        NoNewPrivileges = true;
        PrivateTmp = true;
        ProtectSystem = "full";
        ProtectHome = true;
      };
    };
  };
}
