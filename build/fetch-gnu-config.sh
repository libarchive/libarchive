#!/bin/sh
set -eu

# Review the two scripts at the same GNU config revision before updating these pins.
revision=428664896cf9e92d264976a960c76660938dffce
base_url=https://cgit.git.savannah.gnu.org/cgit/config.git/plain
guess_sha256=ac18bbd7dc3769e1646af49ebba331a391829f4a73579b735dc8d439bd1c7f07
sub_sha256=f9a31e9a3f5b7cbeb8d8c3f2015895a51e7222130114c9c363fcbccd78e4bf6b

config_dir=build/autoconf
staging_dir=$(mktemp -d "$config_dir/.gnu-config.XXXXXXXX")
trap 'rm -f "$staging_dir/config.guess" "$staging_dir/config.sub"; rmdir "$staging_dir"' EXIT
trap 'exit 1' HUP INT TERM

fetch_config_script() {
    name=$1
    expected=$2
    path=$staging_dir/$name

    curl -fsSL --retry 2 --retry-max-time 60 --connect-timeout 10 --max-time 30 \
        --proto '=https' --proto-redir '=https' \
        -o "$path" "$base_url/$name?id=$revision"
    actual=$(perl -MDigest::SHA -e 'print Digest::SHA->new(256)->addfile(shift, "b")->hexdigest' "$path")
    if [ "$actual" != "$expected" ]; then
        printf 'SHA-256 mismatch for GNU %s (expected %s, got %s)\n' \
            "$name" "$expected" "$actual" >&2
        exit 1
    fi
}

fetch_config_script config.guess "$guess_sha256"
fetch_config_script config.sub "$sub_sha256"

# Leave the generated scripts in place until both downloads have been verified.
chmod 755 "$staging_dir/config.guess" "$staging_dir/config.sub"
mv -f "$staging_dir/config.guess" "$staging_dir/config.sub" "$config_dir/"
