import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.Address;
import ghidra.program.model.mem.Memory;
import ghidra.program.model.mem.MemoryBlock;

// Static signature scan for a bone parent table: n entries where every entry is
// -1 (root) or a strictly smaller index, with enough variety to reject zero
// fill. Reports the table address, the int32 immediately before it (often the
// count), and the first entries.
public class ScanParents extends GhidraScript {
    private static final int MAX_ROOTS = 8;

    private boolean plausible(Memory memory, Address base, int count, int width)
            throws Exception {
        // Cheap reject: a parent table cannot start with two zero quads (the
        // root entry is -1, so the first 64-bit word is never zero).
        if (memory.getLong(base) == 0 && memory.getLong(base.add(8)) == 0) {
            return false;
        }
        int roots = 0;
        int distinctLimit = Math.max(8, count / 8);
        java.util.HashSet<Integer> distinct = new java.util.HashSet<>();
        int nonZero = 0;
        for (int i = 0; i < count; i++) {
            if (i >= 32 && distinct.size() < 3) {
                return false;
            }
            if (distinct.size() >= distinctLimit) {
                return nonZero * 2 >= count;
            }
            long raw = memory.getInt(base.add((long) i * width));
            int value;
            if (width == 2) {
                value = (short) raw;
            } else {
                value = (int) raw;
            }
            if (i == 0) {
                if (value != -1 && value != 0) {
                    return false;
                }
                continue;
            }
            if (value == -1) {
                roots++;
                if (roots > MAX_ROOTS) {
                    return false;
                }
                continue;
            }
            if (value < 0 || value >= i) {
                return false;
            }
            if (value != 0) {
                nonZero++;
            }
            distinct.add(value);
        }
        return distinct.size() >= distinctLimit && nonZero * 2 >= count;
    }

    private void report(Memory memory, Address base, int count, int width)
            throws Exception {
        StringBuilder head = new StringBuilder();
        int terms = Math.min(16, count);
        for (int i = 0; i < terms; i++) {
            long raw = memory.getInt(base.add((long) i * width));
            int value = width == 2 ? (short) raw : (int) raw;
            if (i > 0) {
                head.append(',');
            }
            head.append(value);
        }
        String before = "?";
        try {
            before = Integer.toString(memory.getInt(base.subtract(4)));
        } catch (Exception ignored) {
            // start of block
        }
        println("TABLE addr=" + base + " width=" + width + " count=" + count +
                " prevInt32=" + before + " head=[" + head + "]");
    }

    @Override
    public void run() throws Exception {
        String[] args = getScriptArgs();
        int[] counts;
        if (args.length >= 1) {
            counts = new int[args.length];
            for (int i = 0; i < args.length; i++) {
                counts[i] = Integer.decode(args[i]);
            }
        } else {
            counts = new int[] { 655, 656 };
        }
        Memory memory = currentProgram.getMemory();
        int found = 0;
        for (MemoryBlock block : memory.getBlocks()) {
            if (!block.isInitialized() || block.isExecute()) {
                continue;
            }
            println("block " + block.getName() + " " + block.getStart() +
                    ".." + block.getEnd());
            for (int width : new int[] { 2, 4 }) {
                for (int count : counts) {
                    long span = (long) count * width;
                    Address start = block.getStart();
                    Address last = block.getEnd().subtract(span - 1);
                    if (last.compareTo(start) < 0) {
                        continue;
                    }
                    long checked = 0;
                    for (Address cursor = start; cursor.compareTo(last) <= 0;
                            cursor = cursor.add(width)) {
                        checked++;
                        if (!plausible(memory, cursor, count, width)) {
                            continue;
                        }
                        report(memory, cursor, count, width);
                        found++;
                    }
                    println("scan block=" + block.getName() + " width=" + width +
                            " count=" + count + " positions=" + checked);
                }
            }
        }
        println("total tables=" + found);
    }
}
