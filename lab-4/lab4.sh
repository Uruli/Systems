run() { echo; echo "\$ $1"; eval "$1" 2>&1; echo "[код возврата: $?]"; }

echo "##### ОКРУЖЕНИЕ"
run "uname -m"
run "nproc"
run "lscpu | grep -E 'Model name|L1d|L2|L3|Thread|Core'"
run "g++ --version | head -1"

echo; echo "##### ЗАДАЧА A, ЭТАП 1"
run "g++ -O2 -Wall pack.cpp -o pack"
run "./pack"
run "g++ -O0 -g -fsanitize=alignment pack.cpp -o pack_san"
run "./pack_san"

echo; echo "##### ЗАДАЧА A, ЭТАП 2"
run "g++ -O3 -fopt-info-vec-optimized aos_soa.cpp -o aos_soa"
run "./aos_soa"
run "./aos_soa"

echo; echo "##### ЗАДАЧА B, ЭТАП 1"
run "getconf LEVEL1_DCACHE_LINESIZE"
run "cat /sys/devices/system/cpu/cpu0/cache/index0/coherency_line_size"
run "g++ -O2 -pthread -DCL=64 fs.cpp -o fs64"
run "g++ -O2 -pthread -DCL=128 fs.cpp -o fs128"
run "taskset -c 0,1 ./fs64 both 2 100000000 5"
run "taskset -c 0,1 ./fs128 both 2 100000000 5"
run "[ \$(nproc) -ge 4 ] && taskset -c 0-3 ./fs64 both 4 100000000 3 || echo 'меньше 4 ядер, пропущено'"

echo; echo "##### ЗАДАЧА B, ЭТАП 2"
run "which perf; perf --version"
run "sudo sysctl -w kernel.perf_event_paranoid=-1"
run "perf c2c record -o c2c.data -- taskset -c 0,1 ./fs64 A 2 100000000 1"
run "perf c2c report -i c2c.data --stdio | head -150"
