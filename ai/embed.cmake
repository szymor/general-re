# Writes the scripts as byte arrays; string literals would be too long for some compilers.
string(REPLACE "," ";" SCRIPTS "${SCRIPTS}")
set(ARRAYS "")
set(TABLE "")
foreach(file ${SCRIPTS})
  get_filename_component(name ${file} NAME_WE)
  file(READ ${file} hex HEX)
  string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," bytes "${hex}")
  string(REGEX REPLACE "((0x..,){20})" "\\1\n" bytes "${bytes}")
  string(APPEND ARRAYS "const unsigned char k_${name}[] = {\n${bytes}};\n")
  string(APPEND TABLE "  scripts[\"${name}\"] = std::string(reinterpret_cast<const char*>(k_${name}), sizeof k_${name});\n")
endforeach()
file(WRITE ${OUTPUT} "// Generated from ai/scripts.
#include <map>
#include <string>

namespace {
${ARRAYS}}

namespace general {
std::map<std::string, std::string> embeddedScripts();
std::map<std::string, std::string> embeddedScripts() {
  std::map<std::string, std::string> scripts;
${TABLE}  return scripts;
}
}
")
