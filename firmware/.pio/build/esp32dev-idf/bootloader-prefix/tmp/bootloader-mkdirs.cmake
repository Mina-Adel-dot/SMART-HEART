# Distributed under the OSI-approved BSD 3-Clause License.  See accompanying
# file Copyright.txt or https://cmake.org/licensing for details.

cmake_minimum_required(VERSION 3.5)

# If CMAKE_DISABLE_SOURCE_CHANGES is set to true and the source directory is an
# existing directory in our source tree, calling file(MAKE_DIRECTORY) on it
# would cause a fatal error, even though it would be a no-op.
if(NOT EXISTS "D:/PlatformIO/packages/framework-espidf/components/bootloader/subproject")
  file(MAKE_DIRECTORY "D:/PlatformIO/packages/framework-espidf/components/bootloader/subproject")
endif()
file(MAKE_DIRECTORY
  "D:/SMART-HEART/connected-memory/firmware/.pio/build/esp32dev-idf/bootloader"
  "D:/SMART-HEART/connected-memory/firmware/.pio/build/esp32dev-idf/bootloader-prefix"
  "D:/SMART-HEART/connected-memory/firmware/.pio/build/esp32dev-idf/bootloader-prefix/tmp"
  "D:/SMART-HEART/connected-memory/firmware/.pio/build/esp32dev-idf/bootloader-prefix/src/bootloader-stamp"
  "D:/SMART-HEART/connected-memory/firmware/.pio/build/esp32dev-idf/bootloader-prefix/src"
  "D:/SMART-HEART/connected-memory/firmware/.pio/build/esp32dev-idf/bootloader-prefix/src/bootloader-stamp"
)

set(configSubDirs )
foreach(subDir IN LISTS configSubDirs)
    file(MAKE_DIRECTORY "D:/SMART-HEART/connected-memory/firmware/.pio/build/esp32dev-idf/bootloader-prefix/src/bootloader-stamp/${subDir}")
endforeach()
if(cfgdir)
  file(MAKE_DIRECTORY "D:/SMART-HEART/connected-memory/firmware/.pio/build/esp32dev-idf/bootloader-prefix/src/bootloader-stamp${cfgdir}") # cfgdir has leading slash
endif()
