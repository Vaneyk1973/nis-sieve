{
  pkgs ? import <nixpkgs> { },
}:
pkgs.mkShell.override { stdenv = pkgs.clangStdenv; } {
  packages = [
    pkgs.meson
    pkgs.ninja
    pkgs.python3
    pkgs.clang-tools
    pkgs.mesonlsp
  ];
}
