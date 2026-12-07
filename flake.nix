{
  description = "Private and public RPC NixOS configurations for the C++ MMX node";

  inputs = {
    nixpkgs.url = "github:NixOS/nixpkgs/nixos-26.11";
    mmx-src = {
      url = "git+https://github.com/madMAx43v3r/mmx-node.git?ref=refs/tags/v1.5.3&submodules=1";
      flake = false;
    };
  };

  outputs =
    {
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
        profile:
        nixpkgs.lib.nixosSystem {
          modules = [
            ./nix/host.nix
            profile
          ];
        };
    in
    {
      packages.${system}.default = package;

      nixosModules = {
        inherit private public-rpc;
      };

      nixosConfigurations = {
        private = configuration private;
        public-rpc = configuration public-rpc;
      };
    };
}
