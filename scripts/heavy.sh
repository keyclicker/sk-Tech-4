#!/usr/bin/env bash
# Run a build or a long check when no other one runs on this machine.
#
#   scripts/heavy.sh cmake --build --preset linux-release
#
# Worktrees share one queue, so many of them don't add up to many builds.
# A job gets half of the CPUs, at a low priority: SKTECH4_JOBS changes that.
# It gets 60% of the memory, SKTECH4_MEMORY changes that.
set -euo pipefail

lock=${XDG_RUNTIME_DIR:-/tmp}/sktech4-heavy.lock
jobs=${SKTECH4_JOBS:-$(( ($(nproc) + 1) / 2 ))}

export CMAKE_BUILD_PARALLEL_LEVEL=$jobs
export CTEST_PARALLEL_LEVEL=$jobs

# The same file in another worktree is a hit: paths are relative for ccache.
# Debug info then names the worktree that compiled the file first
CCACHE_BASEDIR=$(git rev-parse --show-toplevel)
export CCACHE_BASEDIR
export CCACHE_NOHASHDIR=1

if ! flock --nonblock "$lock" true; then
	echo "heavy.sh: waiting for another job" >&2
fi

# A job that runs out of memory dies alone. Without a limit the kernel ends
# what started it as well: an agent, a terminal
limit=()
if systemd-run --user --scope --quiet true 2>/dev/null; then
	limit=( systemd-run --user --scope --quiet --collect
		-p "MemoryMax=${SKTECH4_MEMORY:-60%}" -p MemorySwapMax=1G )
fi

# taskset holds for tools that count the CPUs by themselves, too
exec flock --close "$lock" "${limit[@]}" \
	nice -n 10 taskset --cpu-list "0-$(( jobs - 1 ))" "$@"
