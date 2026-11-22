import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.Address;
import ghidra.program.model.listing.Function;
import ghidra.program.model.mem.Memory;
import ghidra.program.model.mem.MemoryBlock;

// Raw byte scan (works without analysis) for x86-64 instructions that use a
// given 32-bit displacement: REX.W + opcode + ModRM(mod=10) + disp32.
// Reports the address and containing function for every match.
public class ScanDisp extends GhidraScript {
    private static final int[] OPS = { 0x89, 0x8b, 0x8d, 0x39, 0x3b, 0x01, 0x03 };

    private static boolean isRex(long b) {
        return b == 0x48 || b == 0x49 || b == 0x4c || b == 0x4d;
    }

    @Override
    public void run() throws Exception {
        String[] args = getScriptArgs();
        long[] wanted = new long[args.length];
        for (int i = 0; i < args.length; i++) {
            wanted[i] = Long.decode(args[i]);
        }
        Memory memory = currentProgram.getMemory();
        for (MemoryBlock block : memory.getBlocks()) {
            if (!block.isInitialized() || !block.isExecute()) {
                continue;
            }
            long size = block.getSize();
            if (size > (1L << 28)) {
                continue;
            }
            byte[] bytes = new byte[(int) size];
            memory.getBytes(block.getStart(), bytes);
            println("scan " + block.getName() + " " + block.getStart() +
                    " size=" + size);
            for (int i = 0; i + 7 < bytes.length; i++) {
                if (!isRex(bytes[i] & 0xff)) {
                    continue;
                }
                int op = bytes[i + 1] & 0xff;
                boolean opOk = false;
                for (int candidate : OPS) {
                    if (op == candidate) {
                        opOk = true;
                        break;
                    }
                }
                if (!opOk) {
                    continue;
                }
                if ((bytes[i + 2] & 0xc0) != 0x80) {
                    continue;
                }
                long disp = (bytes[i + 3] & 0xffL) | ((bytes[i + 4] & 0xffL) << 8) |
                        ((bytes[i + 5] & 0xffL) << 16) | ((bytes[i + 6] & 0xffL) << 24);
                for (long value : wanted) {
                    if (disp != value) {
                        continue;
                    }
                    Address address = block.getStart().add(i);
                    Function function = getFunctionContaining(address);
                    println("MATCH addr=" + address + " disp=0x" +
                            Long.toHexString(value) + " op=0x" +
                            Integer.toHexString(op) + " fn=" +
                            (function == null ? "?"
                                    : function.getEntryPoint() + " " + function.getName()));
                }
            }
        }
        println("done");
    }
}
