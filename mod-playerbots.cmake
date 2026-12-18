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

# Explicit source-validation opt-in, never enabled automatically. Both
# modules must be in the same static target; the Core receipt API is also
# required by the C++ runtime gate. Owner approval required before building.
option(COSMIC_DYNAMIC_PASS_BY_BUFF_BUILD "Build guarded Dynamic Buffing candidate" OFF)
if(COSMIC_DYNAMIC_PASS_BY_BUFF_BUILD)
  if(NOT "mod-playerbots" IN_LIST STATIC_SCRIPT_MODULES OR
     NOT "mod-individual-progression" IN_LIST STATIC_SCRIPT_MODULES)
    message(FATAL_ERROR "Dynamic Buffing requires static Playerbots and Individual Progression")
  endif()
  target_compile_definitions(modules PRIVATE
    COSMIC_DYNAMIC_PASS_BY_BUFF_IP_STATIC_BRIDGE=1)
  # Runtime verified switch deliberately not set. Source and gameplay
  # readiness, including native lifecycle and all ten families, remain open.
endif()
