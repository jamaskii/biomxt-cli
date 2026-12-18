@echo off
if not exist build mkdir build
cd build
cmake -G "NMake Makefiles" -DCMAKE_BUILD_TYPE=Release .. -DCMAKE_POLICY_VERSION_MINIMUM=3.5
nmake
cd ..
echo Build complete. Binary at build\bin\biomxt.exe
pause