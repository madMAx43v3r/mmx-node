{
  description = "Private and public RPC NixOS configurations for the C++ MMX node";

  inputs = {
    ghostrack.url = "github:GhostRack-io/nixos-ghostrack";
    nixpkgs.follows = "ghostrack/nixpkgs";
    mmx-src = {
      url = "git+https://github.com/madMAx43v3r/mmx-node.git?ref=refs/tags/v1.5.3&submodules=1";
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

      configuration =
        modules:
        nixpkgs.lib.nixosSystem {
          inherit system modules;
        };
    in
    {
      packages.${system}.default = package;

      nixosModules = {
        inherit private public-rpc;
      };

      nixosConfigurations = {
        private = configuration [
          ./nix/host.nix
          private
        ];
        public-rpc = configuration [
          ghostrack.nixosModules.ghostrack
          {
            system.stateVersion = "26.11";
            networking.firewall.enable = true;
          }
          public-rpc
        ];
      };
    };
}
