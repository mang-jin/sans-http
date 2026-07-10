#!/bin/sh

set -xe

gcc -Wall -Wextra -Werror -pedantic -std=c99 -o main sans_http_test.c sans_http.c
./main
