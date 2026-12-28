#!/usr/bin/env bash
set -u -o pipefail

build_dir="${1:-build-fuzz}"
seconds="${2:-10}"
corpus_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)/corpus"
artifact_root="${build_dir}/fuzz-artifacts"
work_root="$(mktemp -d)"
trap 'rm -rf "${work_root}"' EXIT

status=0

for target in lexer parser sema json ir_validator ir_optimizer llvm_emitter; do
    binary="${build_dir}/saofara_fuzz_${target}"

    if [[ ! -x "${binary}" ]]; then
        echo "missing fuzz target: ${binary}" >&2
        status=1
        continue
    fi

    corpus="${work_root}/${target}"
    artifacts="${artifact_root}/${target}"
    log="${work_root}/${target}.log"
    mkdir -p "${corpus}" "${artifacts}"
    cp -a "${corpus_dir}/${target}/." "${corpus}/"

    echo "=== ${target}: ${seconds}s ==="
    ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 \
    UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
        "${binary}" "${corpus}" \
        -max_total_time="${seconds}" \
        -timeout=5 \
        -rss_limit_mb=1024 \
        -artifact_prefix="${artifacts}/" \
        -print_final_stats=1 >"${log}" 2>&1
    target_status=$?

    tail -n 8 "${log}"

    if [[ ${target_status} -ne 0 ]]; then
        echo "fuzz target ${target} failed with status ${target_status}" >&2
        status=1
    fi
done

exit "${status}"
