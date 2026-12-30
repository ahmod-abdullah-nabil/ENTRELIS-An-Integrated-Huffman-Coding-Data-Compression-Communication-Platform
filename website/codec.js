// Reproduce the desktop codec's byte ordering and canonical assignment
// for the short text preview. The desktop app writes the actual archive.
// Website demo codec - compute the sample codebook and bits in the browser, not the desktop app.
function encodeSample(text) {
  const bytes = new TextEncoder().encode(text);
  const frequencies = new Map();
  for (const byte of bytes)
    frequencies.set(byte, (frequencies.get(byte) || 0) + 1);
  const leaves = Array.from(frequencies, ([byte, count]) => ({ byte, count }));
  const queue = leaves.slice();
  while (queue.length > 1) {
    queue.sort((a, b) => a.count - b.count || a.byte - b.byte);
    const [a, b] = queue.splice(0, 2);
    queue.push({
      count: a.count + b.count,
      byte: Math.min(a.byte, b.byte),
      children: [a, b],
    });
  }
  function visit(node, depth) {
    if (node.children)
      node.children.forEach((child) => visit(child, depth + 1));
    else node.length = Math.max(1, depth);
  }
  if (queue.length) visit(queue[0], 0);
  leaves.sort((a, b) => a.length - b.length || a.byte - b.byte);
  // BigInt keeps canonical shifts from truncating codewords to 32 bits.
  let value = 0n;
  let previous = 0;
  const codes = new Map();
  for (const leaf of leaves) {
    value <<= BigInt(leaf.length - previous);
    leaf.code = value.toString(2).padStart(leaf.length, "0");
    codes.set(leaf.byte, leaf.code);
    previous = leaf.length;
    value++;
  }
  return {
    leaves,
    bits: Array.from(bytes, (byte) => codes.get(byte)).join(""),
    size: bytes.length,
  };
}
