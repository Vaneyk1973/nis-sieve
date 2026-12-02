{
  pkgs ? import <nixpkgs> { },
}:
pkgs.mkShell.override { stdenv = pkgs.clangStdenv; } {
  packages = [
    pkgs.meson
    pkgs.ninja
    pkgs.clang-tools
    pkgs.mesonlsp
  ];
}
