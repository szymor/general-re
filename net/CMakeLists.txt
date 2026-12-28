# Asio (Boost licence) and OpenSSL 3 or newer. Asio has only headers; the system's are used
# if there are any.
find_package(OpenSSL 3.0 REQUIRED)
find_package(Threads REQUIRED)
option(GENERAL_BUNDLED_ASIO "Always download Asio" OFF)
if(NOT GENERAL_BUNDLED_ASIO)
  find_path(ASIO_INCLUDE asio.hpp)
endif()
if(NOT ASIO_INCLUDE)
  include(FetchContent)
  FetchContent_Declare(asio_source
    URL https://github.com/chriskohlhoff/asio/archive/refs/tags/asio-1-40-0.tar.gz
    URL_HASH SHA256=804a4650416f63be74d429ce1ce72d39df9409ed8af4ab23346193561ff5bb97)
  FetchContent_MakeAvailable(asio_source)
  set(asio_source_SOURCE_DIR ${asio_source_SOURCE_DIR} PARENT_SCOPE)
  set(ASIO_INCLUDE ${asio_source_SOURCE_DIR}/include)
endif()

add_library(general_asio STATIC asio.cpp)
target_include_directories(general_asio SYSTEM PUBLIC ${ASIO_INCLUDE})
target_compile_definitions(general_asio PUBLIC ASIO_STANDALONE ASIO_NO_DEPRECATED ASIO_SEPARATE_COMPILATION
  $<$<PLATFORM_ID:Windows>:_WIN32_WINNT=0x0A00>)
target_link_libraries(general_asio PUBLIC OpenSSL::SSL OpenSSL::Crypto Threads::Threads "$<$<PLATFORM_ID:Windows>:ws2_32;mswsock;crypt32;bcrypt>")

add_library(general_net STATIC connection.cpp crypto.cpp messages.cpp view.cpp wire.cpp)
target_link_libraries(general_net PUBLIC general_engine general_asio PRIVATE general_warnings)
