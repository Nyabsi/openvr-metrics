#!/usr/bin/env bash
# Uploads dist/ to Steam with steamcmd. Preview only unless --upload is given.
set -euo pipefail

usage() {
    cat <<USAGE
Usage: packaging/steam/deploy.sh [options]

  --upload          upload for real (default: preview, nothing is sent)
  --generate-only   only write the build script, do not run steamcmd
  --user NAME       Steam account (or \$STEAM_USERNAME)
  --branch NAME     beta branch to set live after uploading
  --desc TEXT       build description (default: the built version)

Environment: STEAMCMD, STEAM_APP_ID, DEPOT_*
USAGE
}

repo=$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)
dist_dir=$repo/dist
work_dir=$repo/out/steam

upload=0 generate_only=0
user=${STEAM_USERNAME:-} branch="" desc=""
while [[ $# -gt 0 ]]; do
    case "$1" in
        --upload)        upload=1 ;;
        --generate-only) generate_only=1 ;;
        --user)          user=${2:?--user needs a value}; shift ;;
        --branch)        branch=${2:?--branch needs a value}; shift ;;
        --desc)          desc=${2:?--desc needs a value}; shift ;;
        -h|--help)       usage; exit 0 ;;
        *)               echo "unknown argument: $1" >&2; usage >&2; exit 2 ;;
    esac
    shift
done

die() { echo "error: $*" >&2; exit 1; }

# shellcheck source=depots.conf
source "$repo/packaging/steam/depots.conf"

[[ $STEAM_APP_ID =~ ^[0-9]+$ ]] || die "STEAM_APP_ID must be a number, got '$STEAM_APP_ID'"
[[ $branch != default && $branch != public ]] \
    || die "Steam does not allow setting the default branch live from a build script, promote the build in Steamworks instead"
[[ $repo$desc$branch != *'"'* ]] || die "double quotes are not supported in paths, --desc or --branch"

declare -A depots=(
    [windows-x64]=$DEPOT_WINDOWS_X64
    [linux-x86_64]=$DEPOT_LINUX_X86_64
    [linux-arm64]=$DEPOT_LINUX_ARM64
)

depot_entries=""
declare -A seen=() versions=()
for target in windows-x64 linux-x86_64 linux-arm64; do
    depot=${depots[$target]}
    if [[ -z $depot ]]; then
        echo "skipping $target: no depot ID configured"
        continue
    fi
    [[ $depot =~ ^[0-9]+$ ]] || die "depot ID for $target must be a number, got '$depot'"
    [[ -z ${seen[$depot]:-} ]] || die "depot $depot is assigned to both ${seen[$depot]} and $target"
    seen[$depot]=$target
    [[ -n $(ls -A "$dist_dir/$target" 2> /dev/null) ]] \
        || die "$dist_dir/$target is missing or empty, run packaging/build.sh $target first"

    version=$(sed -n 's/^version=//p' "$dist_dir/build-info/$target.txt" 2> /dev/null || true)
    version=${version:-unknown}
    versions[$version]+=" $target"

    echo "depot $depot <- dist/$target ($version)"
    depot_entries+="
		\"$depot\"
		{
			\"FileMapping\"
			{
				\"LocalPath\" \"$target/*\"
				\"DepotPath\" \".\"
				\"Recursive\" \"1\"
			}
		}"
done

[[ -n $depot_entries ]] || die "no depot IDs configured, fill in packaging/steam/depots.conf"

if [[ ${#versions[@]} -gt 1 ]]; then
    for version in "${!versions[@]}"; do
        echo "  $version:${versions[$version]}" >&2
    done
    die "the targets in dist/ were built from different versions, rebuild them together with packaging/build.sh"
fi
for version in "${!versions[@]}"; do
    desc=${desc:-$version}
done

preview=1
if [[ $upload -eq 1 ]]; then
    preview=0
fi

set_live=""
if [[ -n $branch ]]; then
    set_live="
	\"SetLive\" \"$branch\""
fi

mkdir -p "$work_dir/output"
script=$work_dir/app_build_$STEAM_APP_ID.vdf
cat > "$script" <<VDF
"AppBuild"
{
	"AppID" "$STEAM_APP_ID"
	"Desc" "$desc"
	"Preview" "$preview"
	"ContentRoot" "$dist_dir"
	"BuildOutput" "$work_dir/output"$set_live
	"Depots"
	{$depot_entries
	}
}
VDF
echo "wrote $script"

if [[ $generate_only -eq 1 ]]; then
    exit 0
fi

steamcmd=${STEAMCMD:-steamcmd}
command -v "$steamcmd" > /dev/null \
    || die "steamcmd not found, install it or point STEAMCMD at it (https://developer.valvesoftware.com/wiki/SteamCMD)"
[[ -n $user ]] || die "no Steam account given, use --user NAME or set STEAM_USERNAME"

if [[ $upload -eq 1 ]]; then
    if [[ ${!versions[*]} == *-dirty ]]; then
        echo "warning: this build was made from a working tree with uncommitted changes (${!versions[*]})" >&2
    fi
    echo "==> uploading build '$desc' of app $STEAM_APP_ID${branch:+ and setting it live on '$branch'}"
else
    echo "==> preview build of app $STEAM_APP_ID, nothing will be uploaded (use --upload to publish)"
fi

exec "$steamcmd" +login "$user" +run_app_build "$script" +quit
