// JSON written the way the repo keeps it: indented, but arrays of numbers (or
// booleans) on
// one line, so each tile row is one line and diffs stay readable.
export function formatJSON(value) {
  const text = JSON.stringify(value, null, 2);
  return (
    text.replace(/\[((?:\s*(?:-?\d+(?:\.\d+)?(?:[eE][+-]?\d+)?|true|false),?)+\s*)\]/g, (_, inner) =>
      "[" + inner.replace(/\s+/g, " ").trim() + "]",
    ) + "\n"
  );
}
