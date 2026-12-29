#!/usr/bin/env bash
# Run the tests against each wheel of a directory, in a new environment with the matching Python.
# Usage: test_wheels.sh DIRECTORY
set -euo pipefail

shopt -s nullglob
wheels=("$1"/*.whl)
if [ ${#wheels[@]} -eq 0 ]; then
    echo "No wheel in $1"
    exit 1
fi

failed=()
for wheel in "${wheels[@]}"; do
    # pysfml11-0.1.0-cp313-cp313-win_amd64.whl -> 3.13
    tag=$(basename "$wheel" | cut -d- -f3)
    version="3.${tag#cp3}"

    echo "::group::Python $version: $(basename "$wheel")"
    run=(uv run --isolated --no-project --python "$version" --with "$wheel" --with pytest --with numpy)
    if ! { "${run[@]}" python -c "import pysfml11; print(pysfml11.__file__); assert 'site-packages' in pysfml11.__file__" \
        && "${run[@]}" pytest -v tests --ci True; }; then
        failed+=("$version")
    fi
    echo "::endgroup::"
done

if [ ${#failed[@]} -gt 0 ]; then
    echo "::error::The tests failed with Python ${failed[*]}"
    exit 1
fi
echo "The tests passed with ${#wheels[@]} wheels"
