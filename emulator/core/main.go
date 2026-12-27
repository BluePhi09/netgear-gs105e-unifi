// Runs single functions of the firmware on the emulator's processor, without the chip around it, for tests/crypto.py.
//
//	core FIRMWARE.ihx
//
// Commands on standard input, numbers in hexadecimal, one line of answer for each:
//
//	w ADDRESS BYTES       writes external memory
//	r ADDRESS LENGTH      reads it
//	c ADDRESS ARGUMENT    calls the function there, bank number in front, with ARGUMENT in dptr, until it returns.
//	                      Answers with its result (dpl), the processor cycles, and the highest the stack got.
package main

import (
	"bufio"
	"encoding/hex"
	"fmt"
	"os"
	"strings"

	"github.com/brennoo/rtl51/pkg/mcs51"
)

const (
	sp, dpl, dph, psbank, ckcon = 0x81, 0x82, 0x83, 0x96, 0x8E
	stack                       = 0x78 // where the firmware's own begins
)

func load(path string) ([]byte, error) {
	text, err := os.ReadFile(path)
	if err != nil {
		return nil, err
	}
	code, base := make([]byte, 1<<24), uint32(0) // bank number, address
	for _, line := range strings.Fields(string(text)) {
		raw, err := hex.DecodeString(line[1:])
		if err != nil || len(raw) < 5 {
			return nil, fmt.Errorf("not Intel hex: %s", line)
		}
		at, data := uint32(raw[1])<<8|uint32(raw[2]), raw[4:len(raw)-1]
		switch raw[3] {
		case 0:
			copy(code[base+at:], data)
		case 4:
			base = (uint32(data[0])<<8 | uint32(data[1])) << 16
		}
	}
	return code, nil
}

func main() {
	code, err := load(os.Args[1])
	if err != nil {
		fmt.Fprintln(os.Stderr, err)
		os.Exit(1)
	}
	var cpu *mcs51.CPU
	cpu = mcs51.NewCPU(func(pc uint16) byte {
		at := uint32(pc)
		if pc >= 0x4000 {
			at |= uint32(cpu.RawSFR(psbank)) << 16
		}
		return code[at]
	})
	cpu.SetRawSFR(ckcon, 0)
	in := bufio.NewScanner(os.Stdin)
	in.Buffer(nil, 1<<20)
	for in.Scan() {
		var what, bytes string
		var at, n uint32
		line := in.Text()
		switch line[0] {
		case 'w':
			fmt.Sscanf(line, "%s %x %s", &what, &at, &bytes)
			data, _ := hex.DecodeString(bytes)
			copy(cpu.XDATA[at:], data)
			fmt.Println("ok")
		case 'r':
			fmt.Sscanf(line, "%s %x %x", &what, &at, &n)
			fmt.Println(hex.EncodeToString(cpu.XDATA[at : at+n]))
		case 'c':
			fmt.Sscanf(line, "%s %x %x", &what, &at, &n)
			cpu.SetRawSFR(psbank, byte(at>>16))
			cpu.SetRawSFR(dpl, byte(n))
			cpu.SetRawSFR(dph, byte(n>>8))
			cpu.IRAM[stack-1], cpu.IRAM[stack] = 0, 0 // it returns to address 0
			cpu.SetRawSFR(sp, stack)
			cpu.PC = uint16(at)
			top, before := byte(0), cpu.Cycles
			for cpu.PC != 0 {
				cpu.Step()
				top = max(top, cpu.RawSFR(sp))
			}
			fmt.Printf("%x %x %x\n", cpu.RawSFR(dpl), cpu.Cycles-before, top)
		}
	}
}
