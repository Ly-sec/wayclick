{
  description = "Wayland auto clicker";

  inputs = {
    nixpkgs.url = "github:NixOS/nixpkgs/nixos-unstable";
  };

  outputs = { self, nixpkgs }:
    let
      system = "x86_64-linux";
      pkgs = import nixpkgs { inherit system; };
    in {
      packages.${system}.default = pkgs.wayclick or (pkgs.stdenv.mkDerivation {
        pname = "wayclick";
        version = "0.1.0";
        src = ./.;
        nativeBuildInputs = with pkgs; [ meson ninja pkg-config ];
        buildInputs = with pkgs; [ gtk4 wayland wayland-protocols ];
        mesonFlags = [ ];
      });

      devShells.${system}.default = pkgs.mkShell {
        packages = with pkgs; [
          just
          meson
          ninja
          pkg-config
          gcc
          gtk4
          wayland
          wayland-protocols
          wayland-scanner
        ];
      };
    };
}
