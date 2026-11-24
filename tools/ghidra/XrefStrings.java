import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.Address;
import ghidra.program.model.mem.Memory;
import ghidra.program.model.mem.MemoryBlock;

import java.util.ArrayList;
import java.util.List;
import java.util.TreeMap;

// Finds references to a curated set of strings WITHOUT full analysis.
// Args: string module-offsets (RVAs), e.g. 0x1155400 ...
//  - CODE: RIP-relative LEA/MOV/CMP in execute blocks whose disp32 lands on
//    the string VA. Containing function comes from the PE .pdata table.
//  - DATA: 8-byte absolute pointers (and 4-byte RVA entries) to the string in
//    non-execute blocks, with surrounding qwords so registration tables are
//    visible. Code-pointer neighbours are resolved through .pdata too.
// Read-only: no functions created, no analysis, nothing written.
public class XrefStrings extends GhidraScript {
    private long imageBase;
    private long textStart;
    private long textEnd;
    private int[] pdBegin;
    private int[] pdEnd;

    private long fnStart(long va) {
        long rva = va - imageBase;
        int lo = 0, hi = pdBegin.length - 1, best = -1;
        while (lo <= hi) {
            int mid = (lo + hi) >>> 1;
            if (pdBegin[mid] <= rva) {
                best = mid;
                lo = mid + 1;
            } else {
                hi = mid - 1;
            }
        }
        if (best >= 0 && rva < pdEnd[best]) {
            return imageBase + pdBegin[best];
        }
        return 0;
    }

    private String hex(long v) {
        return "0x" + Long.toHexString(v);
    }

    private String off(long va) {
        return hex(va - imageBase);
    }

    private static long le32(byte[] b, int i) {
        return (b[i] & 0xffL) | ((b[i + 1] & 0xffL) << 8) |
                ((b[i + 2] & 0xffL) << 16) | ((b[i + 3] & 0xffL) << 24);
    }

    private static long le64(byte[] b, int i) {
        return le32(b, i) | (le32(b, i + 4) << 32);
    }

    private void loadPdata(Memory memory) throws Exception {
        List<int[]> entries = new ArrayList<>();
        for (MemoryBlock block : memory.getBlocks()) {
            if (!".pdata".equals(block.getName()) || !block.isInitialized()) {
                continue;
            }
            byte[] bytes = new byte[(int) block.getSize()];
            memory.getBytes(block.getStart(), bytes);
            for (int i = 0; i + 12 <= bytes.length; i += 12) {
                int b = (int) le32(bytes, i);
                int e = (int) le32(bytes, i + 4);
                if (b > 0 && e > b) {
                    entries.add(new int[] { b, e });
                }
            }
        }
        entries.sort((a, b) -> Integer.compare(a[0], b[0]));
        pdBegin = new int[entries.size()];
        pdEnd = new int[entries.size()];
        for (int i = 0; i < entries.size(); i++) {
            pdBegin[i] = entries.get(i)[0];
            pdEnd[i] = entries.get(i)[1];
        }
        println("pdata functions=" + pdBegin.length);
    }

    @Override
    public void run() throws Exception {
        String[] args = getScriptArgs();
        if (args.length < 1) {
            println("usage: XrefStrings <string-rva-hex> [more rvas]");
            return;
        }
        imageBase = currentProgram.getImageBase().getOffset();
        Memory memory = currentProgram.getMemory();
        TreeMap<Long, String> targets = new TreeMap<>();
        for (String arg : args) {
            long rva = Long.decode(arg);
            targets.put(imageBase + rva, arg);
        }
        loadPdata(memory);
        for (MemoryBlock block : memory.getBlocks()) {
            if (block.isInitialized() && block.isExecute()) {
                textStart = block.getStart().getOffset();
                textEnd = block.getEnd().getOffset() + 1;
                break;
            }
        }

        // --- code xrefs -----------------------------------------------------
        int codeHits = 0;
        for (MemoryBlock block : memory.getBlocks()) {
            if (!block.isInitialized() || !block.isExecute() || block.getSize() > (1L << 28)) {
                continue;
            }
            byte[] bytes = new byte[(int) block.getSize()];
            memory.getBytes(block.getStart(), bytes);
            long blockBase = block.getStart().getOffset();
            println("code scan " + block.getName() + " size=" + bytes.length);
            for (int i = 0; i + 7 < bytes.length; i++) {
                int b0 = bytes[i] & 0xff;
                int opIndex = (b0 >= 0x40 && b0 <= 0x4f) ? i + 1 : i;
                if (opIndex + 6 >= bytes.length) {
                    break;
                }
                int op = bytes[opIndex] & 0xff;
                if (op != 0x8d && op != 0x8b && op != 0x3b) {
                    continue;
                }
                if ((bytes[opIndex + 1] & 0xc7) != 0x05) {
                    continue;  // need mod=00 rm=101 (rip-relative)
                }
                int dispAt = opIndex + 2;
                long disp = le32(bytes, dispAt);
                if (disp > Integer.MAX_VALUE) {
                    disp -= 1L << 32;
                }
                long target = blockBase + dispAt + 4 + disp;
                String label = targets.get(target);
                if (label == null) {
                    continue;
                }
                long instr = blockBase + i;
                long fn = fnStart(instr);
                println("CODE str=" + label + " instr=" + off(instr) +
                        " fn=" + (fn == 0 ? "?" : off(fn)) +
                        " op=" + hex(op) + (opIndex != i ? " rex" : ""));
                if (++codeHits >= 400) {
                    println("code hit cap reached");
                    break;
                }
            }
        }

        // --- data xrefs -----------------------------------------------------
        int dataHits = 0;
        for (MemoryBlock block : memory.getBlocks()) {
            String name = block.getName();
            if (!block.isInitialized() || block.isExecute() || block.getSize() > (1L << 27) ||
                    ".pdata".equals(name) || ".reloc".equals(name)) {
                continue;
            }
            byte[] bytes = null;
            try {
                bytes = new byte[(int) block.getSize()];
                memory.getBytes(block.getStart(), bytes);
            } catch (Exception e) {
                println("block " + name + " not fully readable, chunked fallback");
            }
            long blockBase = block.getStart().getOffset();
            if (bytes != null) {
                dataHits += scanData(bytes, blockBase, targets, dataHits);
            } else {
                int chunk = 64 * 1024;
                byte[] buf = new byte[chunk];
                for (long at = 0; at < block.getSize(); at += chunk) {
                    int want = (int) Math.min(chunk, block.getSize() - at);
                    try {
                        memory.getBytes(block.getStart().add(at), buf, 0, want);
                    } catch (Exception e) {
                        continue;
                    }
                    if (want < chunk) {
                        byte[] tail = new byte[want];
                        System.arraycopy(buf, 0, tail, 0, want);
                        dataHits += scanData(tail, blockBase + at, targets, dataHits);
                    } else {
                        dataHits += scanData(buf, blockBase + at, targets, dataHits);
                    }
                }
            }
            if (dataHits >= 400) {
                println("data hit cap reached");
                break;
            }
        }
        println("done codeHits=" + codeHits + " dataHits=" + dataHits);
    }

    private int scanData(byte[] bytes, long blockBase, TreeMap<Long, String> targets, int soFar) {
        int hits = 0;
        // 8-byte absolute VA pointers, 8-aligned.
        for (int i = 0; i + 8 <= bytes.length; i += 8) {
            long value = le64(bytes, i);
            String label = targets.get(value);
            if (label == null) {
                continue;
            }
            long slot = blockBase + i;
            println("DATA str=" + label + " slot=" + off(slot) + " (ptr64)");
            dumpContext(bytes, i, blockBase);
            if (++hits + soFar >= 400) {
                return hits;
            }
        }
        // 4-byte RVA entries, 4-aligned (offset tables).
        for (int i = 0; i + 4 <= bytes.length; i += 4) {
            long value = le32(bytes, i);
            String label = targets.get(imageBase + value);
            if (label == null) {
                continue;
            }
            long slot = blockBase + i;
            println("DATA str=" + label + " slot=" + off(slot) + " (rva32)");
            dumpContext(bytes, i, blockBase);
            if (++hits + soFar >= 400) {
                return hits;
            }
        }
        return hits;
    }

    private void dumpContext(byte[] bytes, int at, long blockBase) {
        StringBuilder sb = new StringBuilder("    ctx:");
        int from = Math.max(0, at - 32);
        int to = Math.min(bytes.length - 8, at + 40);
        for (int i = from; i <= to; i += 8) {
            long value = le64(bytes, i);
            sb.append(" [").append(off(blockBase + i)).append("]=").append(hex(value));
            if (value >= textStart && value < textEnd) {
                long fn = fnStart(value);
                sb.append("(code fn=").append(fn == 0 ? "?" : off(fn)).append(")");
            }
        }
        println(sb.toString());
    }
}
