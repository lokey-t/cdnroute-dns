"""Cross-build pinned libcurl and Mbed TLS with the Playden PS5 patches."""
import argparse
import hashlib
import os
from pathlib import Path
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
DEPS = ROOT / ".deps"
CURL_MIRROR = "https://github.com/curl/curl/releases/download/curl-8_22_0/curl-8.22.0.tar.xz"
BASE = "https://raw.githubusercontent.com/leolobato/playden-ps5/19a27549e46ddccf20c0bfe99d05ac12efebfaaf"
ASSETS = {
    "curl-8.22.0.tar.xz": (
        CURL_MIRROR,
        "f7ef3ae8a22e521f289803fe93543eb64c329b58aa73a9e224dfd915a2a5f4f7"),
    "mbedtls-3.6.7.tar.bz2": (
        "https://github.com/Mbed-TLS/mbedtls/releases/download/mbedtls-3.6.7/mbedtls-3.6.7.tar.bz2",
        "a7e8bcbec0e6f761b4af24f25677626b35f762f68eef79c08677a363212d11f6"),
    "cacert-2026-09-25.pem": (
        "https://curl.se/ca/cacert-2026-09-25.pem",
        "a41b5d356aea97a529fe27e0f7316d2f9d946d75927476cf9cf1b90637d00505"),
    "curl-ps5-native-nonblock.patch": (
        BASE + "/scripts/network-deps/patches/curl-ps5-native-nonblock.patch",
        "8ad3d3b23ed6c526d89e289c0acc11784df994f6ba99a3d6392cac0f5065e526"),
    "curl-mbedtls-blocked-send.patch": (
        BASE + "/scripts/network-deps/patches/curl-mbedtls-blocked-send.patch",
        "5ce73bd80ee955542b3c052453cf2c09e84da91e347e17334abaf34daf46fd4d"),
}

def run(*args, **kwargs):
    subprocess.run([os.fspath(arg) for arg in args], check=True, **kwargs)

def asset(name):
    url, expected = ASSETS[name]
    target = DEPS / name
    if not target.is_file() or hashlib.sha256(target.read_bytes()).hexdigest() != expected:
        temporary = target.with_suffix(target.suffix + ".part")
        run("curl", "--fail", "--location", "--retry", "2", "--proto", "=https", url, "-o", temporary)
        if hashlib.sha256(temporary.read_bytes()).hexdigest() != expected:
            raise RuntimeError(f"SHA-256 mismatch for {name}")
        temporary.replace(target)
    return target

def source(name):
    package = asset(name)
    directory = DEPS / name.split(".tar.", 1)[0]
    if not directory.exists():
        run("tar", "-xf", package, "-C", DEPS)
    return directory

def apply_curl_patches(directory):
    # A standalone Git work tree keeps patch paths relative to the extracted curl.
    if not (directory / ".git").exists():
        run("git", "init", "--quiet", directory)
    for name in ("curl-ps5-native-nonblock.patch", "curl-mbedtls-blocked-send.patch"):
        patch = asset(name)
        check = subprocess.run(["git", "apply", "--reverse", "--check", os.fspath(patch)],
                               cwd=directory, capture_output=True)
        if check.returncode:
            run("git", "apply", patch, cwd=directory)

def compile_library(name, directory, prefix, toolchain, jobs, flags):
    build = DEPS / ("build-" + name + "-ps5")
    run("cmake", "-S", directory, "-B", build, "-G", "Ninja",
        f"-DCMAKE_TOOLCHAIN_FILE={toolchain.as_posix()}", "-DCMAKE_BUILD_TYPE=Release",
        f"-DCMAKE_INSTALL_PREFIX={prefix.as_posix()}", *flags)
    run("cmake", "--build", build, "--parallel", str(jobs))
    run("cmake", "--install", build)

def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--sdk", type=Path, required=True)
    parser.add_argument("--jobs", type=int, default=4)
    parser.add_argument("--toolchain", type=Path)
    args = parser.parse_args()
    DEPS.mkdir(exist_ok=True)
    prefix = DEPS / "network-ps5"
    toolchain = (args.toolchain or args.sdk / "toolchain" / "prospero.cmake").resolve()
    mbed = source("mbedtls-3.6.7.tar.bz2")
    curl = source("curl-8.22.0.tar.xz")
    ca = asset("cacert-2026-09-25.pem")
    apply_curl_patches(curl)
    for opt in ("MBEDTLS_THREADING_C", "MBEDTLS_THREADING_PTHREAD"):
        run(sys.executable, mbed / "scripts/config.py", "--file",
            mbed / "include/mbedtls/mbedtls_config.h", "set", opt)
    compile_library("mbedtls", mbed, prefix, toolchain, args.jobs, [
        "-DENABLE_PROGRAMS=OFF", "-DENABLE_TESTING=OFF", "-DUSE_SHARED_MBEDTLS_LIBRARY=OFF",
    ])
    compile_library("curl", curl, prefix, toolchain, args.jobs, [
        ("-DCMAKE_C_FLAGS=-DPLAYDEN_PS5_NATIVE_NONBLOCK=1 -fno-stack-protector "
         "-fno-plt -femulated-tls -fvisibility-nodllstorageclass=default"),
        "-DBUILD_CURL_EXE=OFF", "-DBUILD_EXAMPLES=OFF", "-DBUILD_LIBCURL_DOCS=OFF",
        "-DBUILD_MISC_DOCS=OFF", "-DBUILD_TESTING=OFF", "-DBUILD_SHARED_LIBS=OFF",
        "-DHTTP_ONLY=ON", "-DCURL_USE_MBEDTLS=ON", "-DCURL_USE_OPENSSL=OFF",
        "-DCURL_USE_CMAKECONFIG=ON", f"-DMbedTLS_DIR={(prefix / 'lib/cmake/MbedTLS').as_posix()}",
        "-DENABLE_IPV6=ON", "-DENABLE_THREADED_RESOLVER=OFF", "-DCURL_DISABLE_SOCKETPAIR=ON",
        "-DCURL_USE_LIBPSL=OFF", "-DCURL_USE_LIBSSH2=OFF", "-DCURL_ZLIB=OFF",
        "-DCURL_DISABLE_NETRC=ON", "-DHAVE_GETPWUID_R=0", "-DHAVE_GMTIME_R=0",
        "-DHAVE_IF_NAMETOINDEX=0", "-DHAVE_PIPE2=0", "-DHAVE_FCNTL_O_NONBLOCK=0",
        "-DCURL_BROTLI=OFF", "-DCURL_ZSTD=OFF", "-DUSE_NGHTTP2=OFF", "-DUSE_LIBIDN2=OFF",
    ])
    (prefix / "cacert.pem").write_bytes(ca.read_bytes())

if __name__ == "__main__":
    main()
