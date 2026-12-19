cmake_minimum_required(VERSION 3.16)
project(rtl2cpp LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Verilator 官方 CMake 包（提供 verilate() 函数）
find_program(VERILATOR_EXECUTABLE verilator REQUIRED)
execute_process(
  COMMAND ${VERILATOR_EXECUTABLE} -getenv VERILATOR_ROOT
  OUTPUT_VARIABLE VERILATOR_ROOT
  OUTPUT_STRIP_TRAILING_WHITESPACE
)
find_package(verilator HINTS ${VERILATOR_ROOT} REQUIRED)
message(STATUS "Verilator:      ${VERILATOR_EXECUTABLE}")
message(STATUS "VERILATOR_ROOT: ${VERILATOR_ROOT}")

set(RTL_DIR  ${CMAKE_CURRENT_SOURCE_DIR}/rtl)
set(WRAP_DIR ${CMAKE_CURRENT_SOURCE_DIR}/verif/wrappers)
set(RTL_ALL
  ${RTL_DIR}/serial_adder.sv
  ${RTL_DIR}/shift_add_mul.sv
  ${RTL_DIR}/sat_clamp.sv
  ${RTL_DIR}/varlat_mod.sv
  ${RTL_DIR}/parallel_pipe.sv
  ${RTL_DIR}/stream_system.sv
  ${RTL_DIR}/top.sv
)

# 有意保留的 RTL 写法对应的 lint waiver（黄金 RTL 不改动）
set(VL_ARGS
  --assert
  -Wall
  -Wno-DECLFILENAME
  -Wno-UNUSEDSIGNAL
  -Wno-UNUSEDPARAM
  -Wno-WIDTHTRUNC
  -Wno-WIDTHEXPAND
  -Wno-SYNCASYNCNET
  -Wno-PINCONNECTEMPTY
)

enable_testing()

# add_vtb(<name> <top_module> <tb_cpp> [TRACE] SOURCES <sv...>)
# 每个模块：add_executable + verilate() 一步完成模型生成/编译/链接，再注册 ctest
function(add_vtb NAME TOP TB_SRC)
  cmake_parse_arguments(V "TRACE" "" "SOURCES" ${ARGN})
  set(TRACE_OPT "")
  if(V_TRACE)
    set(TRACE_OPT TRACE)
  endif()

  add_executable(${NAME} ${TB_SRC})
  target_include_directories(${NAME} PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/cpp_model
    ${CMAKE_CURRENT_SOURCE_DIR}/verif/common
  )
  verilate(${NAME}
    SOURCES ${V_SOURCES}
    TOP_MODULE ${TOP}
    PREFIX V${TOP}
    ${TRACE_OPT}
    VERILATOR_ARGS ${VL_ARGS}
  )
  add_test(NAME ${NAME} COMMAND ${NAME})
endfunction()

# ①② 组合模块：原生端口，无需 wrapper
add_vtb(tb_serial_adder serial_adder verif/tb_serial_adder.cpp
        SOURCES ${RTL_DIR}/serial_adder.sv)
add_vtb(tb_shift_add_mul shift_add_mul verif/tb_shift_add_mul.cpp
        SOURCES ${RTL_DIR}/shift_add_mul.sv)

# ③④⑤⑥⑦⑧⑩ 流模块：wrapper 展平 stream_if，携带全部 RTL 源保证解析
add_vtb(tb_fir_mod fir_mod_wrap verif/tb_fir_mod.cpp
        SOURCES ${WRAP_DIR}/fir_mod_wrap.sv ${RTL_ALL})
add_vtb(tb_sat_clamp sat_clamp_wrap verif/tb_sat_clamp.cpp
        SOURCES ${WRAP_DIR}/sat_clamp_wrap.sv ${RTL_ALL})
add_vtb(tb_varlat_mod varlat_mod_wrap verif/tb_varlat_mod.cpp
        SOURCES ${WRAP_DIR}/varlat_mod_wrap.sv ${RTL_ALL})
add_vtb(tb_gen_mod gen_mod_wrap verif/tb_gen_mod.cpp
        SOURCES ${WRAP_DIR}/gen_mod_wrap.sv ${RTL_ALL})
add_vtb(tb_sync_fifo sync_fifo_wrap verif/tb_sync_fifo.cpp
        SOURCES ${WRAP_DIR}/sync_fifo_wrap.sv ${RTL_ALL})
add_vtb(tb_sink_mod sink_mod_wrap verif/tb_sink_mod.cpp
        SOURCES ${WRAP_DIR}/sink_mod_wrap.sv ${RTL_ALL})
add_vtb(tb_parallel_pipe parallel_pipe_wrap verif/tb_parallel_pipe.cpp
        SOURCES ${WRAP_DIR}/parallel_pipe_wrap.sv ${RTL_ALL})

# ⑨ 顶层端到端对拍（带 VCD 波形）
add_vtb(tb_top top tb/tb_top.cpp TRACE SOURCES ${RTL_ALL})
