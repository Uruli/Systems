run() { echo; echo "\$ $1"; eval "$1" 2>&1; echo "[код возврата: $?]"; }

echo "##### ОКРУЖЕНИЕ"
run "uname -m"
run "gcc --version | head -1"

echo; echo "##### ЭТАП 1. MARK-AND-SWEEP"
run "gcc -std=c11 -Wall -Wextra -O1 -g -fsanitize=address,undefined ms.c -o ms"
run "./ms"
run "gcc -std=c11 -O0 -DRECURSIVE ms.c -o ms_rec"
run "./ms_rec rec"

echo; echo "##### ЭТАП 2. COPYING GC"
run "gcc -std=c11 -Wall -Wextra -O1 -g -fsanitize=address,undefined copy.c -o copy"
run "./copy"

echo; echo "##### ЭТАП 3. GENERATIONAL GC"
run "gcc -std=c11 -Wall -Wextra -O1 -g -fsanitize=address,undefined gen.c -o gen"
run "./gen"
