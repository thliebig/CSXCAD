#!/usr/bin/env python3
"""Build static zlib and HDF5 (C + HL) into a prefix, for the wheels.

    python build_wheel_deps.py PREFIX

The same on Linux (manylinux/musllinux containers), macOS and Windows; only
the standard library, CMake and a C compiler are needed. The sources are
pinned by version and SHA-256. Does nothing if PREFIX already holds them
(CI cache).

Static, so that the wheel brings no libhdf5 of its own name, which h5py
also brings: only one of them can be loaded per process on Windows.
Bump a version together with its licence in third_party/licenses/.
"""

import hashlib
import os
import shutil
import subprocess
import sys
import tarfile
import tempfile
import urllib.request

ZLIB = ("https://github.com/madler/zlib/releases/download/v1.3.2/zlib-1.3.2.tar.gz",
        "bb329a0a2cd0274d05519d61c667c062e06990d72e125ee2dfa8de64f0119d16")
HDF5 = ("https://github.com/HDFGroup/hdf5/releases/download/2.2.0/hdf5-2.2.0.tar.gz",
        "1a1ab8209b35586fbc1aa279ba76d102130b95badcb20ca329587219112d8c16")

STAMP = "csxcad-wheel-deps.txt"


def fetch(url, sha256, dest):
    path = os.path.join(dest, url.rsplit("/", 1)[1])
    print("download", url, flush=True)
    with urllib.request.urlopen(url) as r, open(path, "wb") as f:
        shutil.copyfileobj(r, f)
    with open(path, "rb") as f:
        digest = hashlib.sha256(f.read()).hexdigest()
    if digest != sha256:
        sys.exit("%s: SHA-256 %s, expected %s" % (path, digest, sha256))
    with tarfile.open(path) as tar:
        # the HDF5 archive lists ./hdf5-x.y.z/...
        names = [os.path.normpath(n) for n in tar.getnames()]
        top = [n for n in names if n != "."][0].split(os.sep)[0]
        if sys.version_info >= (3, 12):
            tar.extractall(dest, filter="data")
        else:
            tar.extractall(dest)
    return os.path.join(dest, top)


def cmake(src, build, prefix, options):
    common = ["-DCMAKE_BUILD_TYPE=Release",
              "-DCMAKE_INSTALL_PREFIX=" + prefix,
              "-DCMAKE_PREFIX_PATH=" + prefix,
              # linked into the shared libCSXCAD
              "-DCMAKE_POSITION_INDEPENDENT_CODE=ON"]
    subprocess.run(["cmake", "-S", src, "-B", build] + common + options, check=True)
    subprocess.run(["cmake", "--build", build, "--config", "Release", "--parallel"], check=True)
    subprocess.run(["cmake", "--install", build, "--config", "Release"], check=True)


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    prefix = os.path.abspath(sys.argv[1])
    stamp = os.path.join(prefix, STAMP)
    wanted = "%s\n%s\n" % (ZLIB[0], HDF5[0])
    if os.path.exists(stamp) and open(stamp).read() == wanted:
        print("zlib and HDF5 already in", prefix)
        return

    with tempfile.TemporaryDirectory() as tmp:
        zlib = fetch(*ZLIB, tmp)
        cmake(zlib, os.path.join(tmp, "build-zlib"), prefix, [
            "-DZLIB_BUILD_SHARED=OFF",
            "-DZLIB_BUILD_STATIC=ON",
            "-DZLIB_BUILD_TESTING=OFF"])

        hdf5 = fetch(*HDF5, tmp)
        cmake(hdf5, os.path.join(tmp, "build-hdf5"), prefix, [
            "-DBUILD_SHARED_LIBS=OFF",
            "-DBUILD_STATIC_LIBS=ON",
            "-DBUILD_TESTING=OFF",
            "-DHDF5_BUILD_TOOLS=OFF",
            "-DHDF5_BUILD_EXAMPLES=OFF",
            "-DHDF5_BUILD_HL_LIB=ON",
            "-DHDF5_BUILD_CPP_LIB=OFF",
            "-DHDF5_BUILD_FORTRAN=OFF",
            "-DHDF5_BUILD_JAVA=OFF",
            "-DHDF5_BUILD_DOC=OFF",
            "-DHDF5_NO_PACKAGES=ON",
            # deflate, for compressed datasets in disc-material and mode files
            "-DHDF5_ENABLE_ZLIB_SUPPORT=ON",
            "-DHDF5_USE_ZLIB_STATIC=ON",
            "-DZLIB_ROOT=" + prefix,
            "-DHDF5_ENABLE_SZIP_SUPPORT=OFF"])

    with open(stamp, "w") as f:
        f.write(wanted)


if __name__ == "__main__":
    main()
