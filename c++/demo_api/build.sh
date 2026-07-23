#!/usr/bin/env bash
set -e

# Default settings
BUILD_TYPE="Release"
CLEAN_BUILD=false
PARALLEL_JOBS=""

# Parse flags
for arg in "$@"; do
    case $arg in
        -d|--debug)
            BUILD_TYPE="Debug"
            ;;
        -c|--clean)
            CLEAN_BUILD=true
            ;;
        -j|--jobs)
            PARALLEL_JOBS="-j"
            ;;
    esac
done

SCRIPT_DIR="$( cd "$( dirname "${BASH_SOURCE[0]}" )" && pwd )"
ROOT_DIR="${SCRIPT_DIR}/../.."

echo "c [DEMO BUILD] Step 0: Ensuring core libbipe.a is built..."
cd "${ROOT_DIR}"
./build.sh $PARALLEL_JOBS

cd "${SCRIPT_DIR}"

if [ "$CLEAN_BUILD" = true ]; then
    rm -rf build
fi

mkdir -p build
cd build

cmake .. -DCMAKE_BUILD_TYPE=${BUILD_TYPE}
make $PARALLEL_JOBS
echo "c [DEMO BUILD] Complete! Executable created at c++/demo_api/build/demo_api"
