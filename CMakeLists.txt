cmake_minimum_required(VERSION 3.20)
project(kate-scl VERSION 0.1 LANGUAGES CXX)
# Installs: syntax definition, indenter + command scripts, scl-lint, Kate plugin.
include(GNUInstallDirs)

install(FILES syntax/scl.xml DESTINATION ${CMAKE_INSTALL_DATADIR}/org.kde.syntax-highlighting/syntax)
install(FILES script/indentation/scl.js DESTINATION ${CMAKE_INSTALL_DATADIR}/katepart5/script/indentation)
install(FILES script/commands/scl.js DESTINATION ${CMAKE_INSTALL_DATADIR}/katepart5/script/commands)

enable_testing()
add_subdirectory(plugin)
