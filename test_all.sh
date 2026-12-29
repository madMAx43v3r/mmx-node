#!/bin/bash

set -e

rm -rf tmp

./scripts/reset_coverage.sh

echo "Unit tests [mmx_tests]"
./build/test/mmx_tests

echo "Unit tests [test_simulation]"
./build/test/test_simulation

echo "Unit tests [test_mem_hash_shifts]"
./build/test/test_mem_hash_shifts

echo "Unit tests [test_database]"
./build/test/test_database

echo "Unit tests [vm_engine_tests]"
./build/test/vm_engine_tests

echo "Unit tests [vm_storage_tests]"
./build/test/vm_storage_tests

./test/vm/engine_tests.sh

./test/vm/contract_tests.sh

