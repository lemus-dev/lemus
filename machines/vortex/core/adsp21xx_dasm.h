// license:BSD-3-Clause
// copyright-holders:Aaron Giles

#pragma once
// ADSP-21xx disassembler, ported from MAME (BSD-3-Clause, Aaron Giles).
#include <cstdint>
#include <ostream>

namespace vortex {

class adsp21xx_disassembler
{
public:
	adsp21xx_disassembler() = default;
	// Writes one instruction's text; returns its length in words (always 1).
	uint32_t disassemble(std::ostream &stream, uint32_t pc, uint32_t op);

private:
	static const char *const flag_change[];
	static const char *const mode_change[];
	static const char *const alu_xop[];
	static const char *const alu_yop[];
	static const char *const alu_dst[];
	static const char *const mac_xop[];
	static const char *const mac_yop[];
	static const char *const mac_dst[];
	static const char *const shift_xop[];
	static const char *const reg_grp[][16];
	static const char *const dual_xreg[];
	static const char *const dual_yreg[];
	static const char *const condition[];
	static const char *const do_condition[];
	static const char *const alumac_op[][2];
	static const char *const shift_op[];
	static const char *const shift_by_op[];
	static const char *const constants[];

	void alumac(std::ostream &stream, int dest, uint32_t op);
	void aluconst(std::ostream &stream, int dest, uint32_t op);

};

} // namespace vortex
