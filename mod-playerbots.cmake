# Included by the core's modules/CMakeLists.txt after the `modules` target exists.
#
# The core links the MySQL client library privately into its `database` target,
# so its include directories do not reach module code. PlayerbotsDatabase.cpp
# needs the complete MySQLPreparedStatement type (which pulls in mysql.h) and
# Playerbots.cpp uses ER_BAD_DB_ERROR from mysqld_error.h. Linking the imported
# `mysql` target here propagates those include directories to the module build.
target_link_libraries(modules
  PRIVATE
    mysql)

# Opt-in release build. With this option ON, use the same runtime, upgrade
# and restricted-Thorns definitions as the owner-tested candidate.
# Runtime activation remains a separate restart-only config request (OFF).
option(COSMIC_DYNAMIC_PASS_BY_BUFF_BUILD "Build Vanilla Dynamic Playerbot Buffing" OFF)
option(COSMIC_DYNAMIC_PASS_BY_BUFF_DIAGNOSTICS "Enable bounded Dynamic Buffing diagnostic logs" OFF)
if(COSMIC_DYNAMIC_PASS_BY_BUFF_BUILD)
  if(NOT "mod-playerbots" IN_LIST STATIC_SCRIPT_MODULES OR
     NOT "mod-individual-progression" IN_LIST STATIC_SCRIPT_MODULES)
    message(FATAL_ERROR "Dynamic Buffing requires static Playerbots and Individual Progression")
  endif()
  target_compile_definitions(modules PRIVATE
    COSMIC_DYNAMIC_PASS_BY_BUFF_IP_STATIC_BRIDGE=1
    COSMIC_DYNAMIC_PASS_BY_BUFF_RUNTIME_VERIFIED=1
    COSMIC_DYNAMIC_PASS_BY_BUFF_UPGRADE_VERIFIED=1
    COSMIC_DYNAMIC_PASS_BY_BUFF_THORNS_CONTEXT_VERIFIED=1)
  if(COSMIC_DYNAMIC_PASS_BY_BUFF_DIAGNOSTICS)
    target_compile_definitions(modules PRIVATE COSMIC_DYNAMIC_PASS_BY_BUFF_DIAGNOSTICS_ENABLED=1)
  endif()
endif()
