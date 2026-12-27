{
  description = "Private, public RPC, and public seed NixOS configurations for the C++ MMX node";

  inputs = {
    ghostrack.url = "github:GhostRack-io/nixos-ghostrack";
    nixpkgs.follows = "ghostrack/nixpkgs";
    mmx-src = {
      url = "git+https://github.com/madMAx43v3r/mmx-node.git?rev=da8a2fe1d788d2c653748d7f879bac7392938137&allRefs=1&submodules=1";
      flake = false;
    };
  };

  outputs =
    {
      ghostrack,
      nixpkgs,
      mmx-src,
      ...
    }:
    let
      system = "x86_64-linux";
      pkgs = nixpkgs.legacyPackages.${system};
      package = pkgs.callPackage ./nix/package.nix { src = mmx-src; };

      private = {
        imports = [ ./nix/node.nix ];
        services.mmx-node = {
          enable = true;
          inherit package;
        };
      };

      public-rpc = {
        imports = [
          private
          ./nix/public-rpc.nix
        ];
      };

      public-seed =
        { pkgs, ... }:
        let
          routerConfig = pkgs.writeTextDir "Router.json" (
            builtins.toJSON {
              host = "0.0.0.0";
              max_connections = 500;
            }
          );
        in
        {
          imports = [ private ];

          services.mmx-node.extraConfigDirectories = [ "${routerConfig}" ];
          networking.firewall.allowedTCPPorts = [ 11337 ];
        };

      ghostrackGuest = {
        imports = [ ghostrack.nixosModules.ghostrack ];
        system.stateVersion = "26.11";
        networking.firewall.enable = true;
      };

      configuration =
        modules:
        nixpkgs.lib.nixosSystem {
          inherit system modules;
        };
    in
    {
      packages.${system}.default = package;

      nixosModules = {
        inherit private public-rpc public-seed;
      };

      nixosConfigurations = {
        private = configuration [
          ./nix/host.nix
          private
        ];
        public-rpc = configuration [
          ghostrackGuest
          public-rpc
        ];
        public-seed = configuration [
          ghostrackGuest
          public-seed
        ];
      };
    };
}
