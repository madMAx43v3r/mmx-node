{
  lib,
  stdenv,
  src,
  autoconf,
  automake,
  cmake,
  jemalloc,
  libtool,
  makeWrapper,
  miniupnpc,
  ocl-icd,
  opencl-headers,
  pkg-config,
  symlinkJoin,
  zlib,
  zstd,
}:
let
  unwrapped = stdenv.mkDerivation (finalAttrs: {
    pname = "mmx-node";
    version = "1.5.3-1-g${builtins.substring 0 8 src.rev}";
    inherit src;

    nativeBuildInputs = [
      autoconf
      automake
      cmake
      libtool
      pkg-config
    ];

    buildInputs = [
      jemalloc
      miniupnpc
      ocl-icd
      opencl-headers
      zlib
      zstd
    ];

    cmakeBuildType = "Release";
    cmakeFlags = [
      "-DGIT_BUILD_VERSION=v${finalAttrs.version}"
      "-DGIT_BUILD_COMMIT=${src.rev}"
      "-DNODE_INSTALL_PATH=share/mmx-node"
      "-DVNX_BUILD_TOOLS=ON"
      "-DMMX_BUILD_TESTS=OFF"
      "-DDISABLE_CUDA=ON"
      "-DDISABLE_QT=ON"
    ];

    preConfigure = ''
      pushd lib/secp256k1
      ./autogen.sh
      CFLAGS=-fPIC ./configure --disable-shared --disable-tests --disable-benchmark --with-pic
      make -j"$NIX_BUILD_CORES"
      popd
    '';

    meta = {
      description = "MMX mainnet node";
      homepage = "https://mmx.network";
      license = lib.licenses.asl20;
      mainProgram = "mmx_node";
      platforms = [ "x86_64-linux" ];
    };
  });

in
symlinkJoin {
  inherit (unwrapped) name meta;
  paths = [ unwrapped ];
  nativeBuildInputs = [ makeWrapper ];
  postBuild = ''
    # VNX tools installed by the subproject need the package's own shared libraries.
    for executable in "$out"/bin/vnx*; do
      wrapProgram "$executable" --prefix LD_LIBRARY_PATH : "${unwrapped}/lib"
    done
  '';
}
