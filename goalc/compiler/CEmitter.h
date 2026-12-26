#pragma once

/*!
 * @file CEmitter.h
 * Generate C source for a FileEnv, for targets the compiler has no native backend for (currently
 * 32-bit ARM, for the PS Vita).
 *
 * The object file still holds all static data and link data, and is loaded by the usual linker.
 * Each function in it is replaced with a small descriptor that the runtime points at the C version
 * of the function, which is built into the runtime ahead of time. See game/kernel/aot/goal_aot.h
 * for the runtime side.
 */

#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "common/common_types.h"
#include "common/versions/versions.h"

#include "goalc/emitter/ObjectGenerator.h"

struct IRegister;
class FileEnv;
class FunctionEnv;
class RegVal;
class TypeSystem;

class CEmitter {
 public:
  // size of the descriptor which replaces a function's code
  static constexpr int DESCRIPTOR_SIZE = 8;

  CEmitter(FileEnv* env, GameVersion version);

  /*!
   * Generate the C source. The ObjectGenerator must have already laid out the object file.
   */
  std::string run(const emitter::ObjectGenerator& gen, const std::vector<int>& function_offsets);

  // Helpers for the IRs:

  // add a statement to the current function
  void line(const std::string& text);
  // C expression for the value of a register, in its own class
  std::string read(const RegVal* rv);
  // assign a C expression, already in the class of dst, to a register
  void write(const RegVal* dst, const std::string& value);
  // assign one register to another, converting between register classes
  void move(const RegVal* dst, const RegVal* src);
  // C expression for the address of a symbol
  std::string symbol(const std::string& name);
  // C expression for the GOAL address of static data
  std::string static_addr(const emitter::StaticRecord& rec, int offset);
  // C expression for the GOAL address of a function in this file
  std::string function_addr(const FunctionEnv* func);
  std::string label(int ir_idx);

 private:
  // registers with a meaning outside of the function
  enum class SpecialReg { NONE, PP, ST, OFF, SP };

  void do_function(FunctionEnv* env);
  SpecialReg get_special(const IRegister& ireg) const;
  std::string c_function_name(const FunctionEnv* env) const;
  std::string c_function_decl(FunctionEnv* env, bool names) const;

  FileEnv* m_env = nullptr;
  GameVersion m_version;
  const emitter::ObjectGenerator* m_gen = nullptr;
  std::vector<int> m_function_offsets;
  std::unordered_map<const FunctionEnv*, int> m_function_ids;
  std::unordered_map<std::string, int> m_symbol_ids;
  std::vector<std::string> m_symbols;

  std::string m_code;
  int m_current_ir = -1;
  std::unordered_set<int> m_jump_targets;
  std::unordered_map<int, SpecialReg> m_special_regs;
};

// C identifier for a GOAL name
std::string c_mangle(const std::string& name);
