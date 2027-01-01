#
#   builds the rocprofiler-register library
#
add_library(rocprofiler-register SHARED)
add_library(rocprofiler-register::rocprofiler-register ALIAS rocprofiler-register)

add_subdirectory(details)

target_sources(rocprofiler-register PRIVATE rocprofiler_register.cpp)

# The public header uses this to distinguish the DLL's definitions from its
# consumers on PE/COFF. CMake's automatic export symbol name is not reliable
# for a target containing a hyphen.
target_compile_definitions(rocprofiler-register PRIVATE ROCPROFILER_REGISTER_EXPORTS=1)

if(ROCPROFILER_REGISTER_BUILD_TESTS)
    # make sure header is C-compatible
    target_sources(rocprofiler-register PRIVATE rocprofiler_register.c)
endif()

target_include_directories(
    rocprofiler-register
    PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_BINARY_DIR}
            ${PROJECT_SOURCE_DIR}/source ${PROJECT_BINARY_DIR}/source)

target_link_libraries(
    rocprofiler-register
    PUBLIC rocprofiler-register::headers
    PRIVATE fmt::fmt glog::glog rocprofiler-register::build-flags
            rocprofiler-register::memcheck rocprofiler-register::stdcxxfs
            rocprofiler-register::dl)

set_target_properties(rocprofiler-register PROPERTIES OUTPUT_NAME rocprofiler-register)
if(WIN32)
    # PE/COFF does not use ELF SONAMEs. Export the public C entry points from
    # the DLL; client libraries export their own import functions separately.
    set_target_properties(rocprofiler-register PROPERTIES WINDOWS_EXPORT_ALL_SYMBOLS ON)
else()
    set_target_properties(
        rocprofiler-register PROPERTIES SOVERSION ${PROJECT_VERSION_MAJOR}
                                        VERSION ${PROJECT_VERSION})
endif()

if(ROCPROFILER_REGISTER_BUILD_DEFAULT_ATTACHMENT)
    target_compile_definitions(rocprofiler-register PRIVATE ROCP_REG_DEFAULT_ATTACHMENT=1)
endif()

install(
    TARGETS rocprofiler-register
    COMPONENT core
    EXPORT ${PROJECT_NAME}-library-targets
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR})
