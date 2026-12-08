// Checks that the dashboard's JavaScript rules give the same answers as the
// C++ engine's tests (src/main.cpp, runTests). Run: node web/parity.test.js
const assert = require('assert');
const { simulate } = require('./app.js');

const textbook = [7, 0, 1, 2, 0, 3, 0, 4, 2, 3, 0, 3, 2, 1, 2, 0, 1, 7, 0, 1];
const belady = [1, 2, 3, 4, 1, 2, 5, 1, 2, 3, 4, 5];

const expected = { OPT: 9, LFU: 11, LRU: 12, LIFO: 12, MFU: 12, CLOCK: 14, FIFO: 15 };
for (const [algo, faults] of Object.entries(expected)) {
  assert.strictEqual(simulate(algo, textbook, 3).faults, faults, `${algo} on the textbook string`);
}

const beladyExpected = {
  FIFO: [12, 9, 10, 5, 5],
  LRU: [12, 10, 8, 5, 5],
  OPT: [9, 7, 6, 5, 5]
};
for (const [algo, faults] of Object.entries(beladyExpected)) {
  const got = [2, 3, 4, 5, 6].map(f => simulate(algo, belady, f).faults);
  assert.deepStrictEqual(got, faults, `${algo} on Bélády's string`);
}

// Clock second chance: same case as the C++ test
const clock = simulate('CLOCK', [1, 2, 3, 4, 2, 5], 3);
assert.strictEqual(clock.faults, 5);

console.log('Web parity: all checks passed');
