import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.Address;
import ghidra.program.model.listing.Instruction;

public class ListRange extends GhidraScript {
    @Override
    public void run() throws Exception {
        String[] args = getScriptArgs();
        long start = Long.decode(args[0]);
        int length = Integer.decode(args[1]);
        Address address = currentProgram.getImageBase().add(start);
        Address stop = currentProgram.getImageBase().add(start + length);
        while (address.compareTo(stop) < 0) {
            Instruction instruction = getInstructionAt(address);
            if (instruction == null) {
                disassemble(address);
                instruction = getInstructionAt(address);
            }
            if (instruction == null) {
                println(address + ": <no instruction>");
                address = address.add(1);
                continue;
            }
            println(instruction.getAddress() + ": " + instruction);
            address = address.add(instruction.getLength());
        }
    }
}
