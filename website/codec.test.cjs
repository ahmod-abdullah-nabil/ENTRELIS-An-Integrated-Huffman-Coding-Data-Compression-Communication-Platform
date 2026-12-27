const test = require("node:test");
const assert = require("node:assert/strict");
const fs = require("node:fs");
const vm = require("node:vm");
const path = require("node:path");
const source = fs.readFileSync(path.join(__dirname, "codec.js"), "utf8");
const encode = vm.runInNewContext(source + "\nencodeSample", { TextEncoder });

test("canonical codes match desktop examples", () => {
  assert.equal(encode("ABBA").bits, "0110");
  assert.equal(encode("BANANA").bits, "100110110");
  assert.equal(encode("ABRACADABRA").bits, "01101001110011110110100");
});
test("empty and single-symbol messages", () => {
  assert.equal(encode("").bits, "");
  assert.equal(encode("aaaaaaaa").bits, "00000000");
});
test("UTF-8 uses byte frequencies and prefix-free codes", () => {
  const { size, bits, leaves } = encode("বা中");
  assert.equal(size, 9);
  assert.equal(bits.length, 25);
  assert.equal(leaves.length, 7);
  for (const a of leaves)
    for (const b of leaves) {
      if (a !== b) assert(!b.code.startsWith(a.code));
    }
});
