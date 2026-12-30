. "$(dirname "$0")/env.sh"; cd ~/b9-$1; T=$2; F=$3
cmake -S test -B test/build-asan -G Ninja -DCMAKE_BUILD_TYPE=Debug -DCMAKE_CXX_FLAGS="-fsanitize=address,undefined -fno-omit-frame-pointer -O1" -DPython3_EXECUTABLE=/usr/bin/python3 "${FC[@]}" >/dev/null 2>&1
ninja -C test/build-asan -j6 $T 2>&1 | grep -E "error|FAILED" ; timeout 60 $(find test/build-asan -type f -name $T) --gtest_filter="$F" 2>&1 | head -${H:-45}
