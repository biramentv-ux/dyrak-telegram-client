$ErrorActionPreference='Stop'
$root=Split-Path -Parent $PSScriptRoot
Push-Location $root
try {
 if (!(Test-Path -LiteralPath 'C:\msys64\ucrt64\bin\g++.exe')) { throw 'MSYS2 UCRT64 GCC is required at C:\msys64\ucrt64\bin.' }
 $dest=(New-Item -ItemType Directory -Force 'build\phase0-deps'|Select-Object -ExpandProperty FullName)
 $packages=@(
  @('tdlib-1.8.68-2','156201075994045e3d0c3a885040f9ef974785d932afc5e07c4459381363fa04'),
  @('openssl-4.1.1-2','13573870b96706a91d1670f641aaf9828d471105a272f14ef01eba9c9d66dfaf'),
  @('nlohmann-json-3.12.0-1','11dca2f0b7b4ddc39acab59bcfbe745512e963d33da4c95c17997c39e8f50a27'),
  @('ninja-1.13.2-1','514685563a84a6ebddbbeee7bbafae5f3994e363c49364fc4507fabcaa049f2b'),
  @('zlib-1.4-2','172541cf5e2391a402f092104988699b0163129d22be1d6b4b201bfb84af6fcf')
 )
 foreach($entry in $packages){
   $file='mingw-w64-ucrt-x86_64-'+$entry[0]+'-any.pkg.tar.zst'
   $path=Join-Path $dest $file
   if(!(Test-Path -LiteralPath $path)){
     & curl.exe -fLSs --proto '=https' --proto-redir '=https' --max-time 120 --retry 1 -o ($path+'.part') ('https://mirror.msys2.org/mingw/ucrt64/'+$file)
     if($LASTEXITCODE -ne 0){throw ('Download failed: '+$file)}
     if((Get-FileHash -LiteralPath ($path+'.part') -Algorithm SHA256).Hash -ne $entry[1]){throw ('Hash failed: '+$file)}
     Move-Item -LiteralPath ($path+'.part') -Destination $path
   }
   if((Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash -ne $entry[1]){throw ('Hash failed: '+$file)}
   & tar.exe -xf $path -C $dest ucrt64
   if($LASTEXITCODE -ne 0){throw ('Extraction failed: '+$file)}
   Write-Output ('Verified '+$file)
 }
 $dep=(Resolve-Path 'build\phase0-deps\ucrt64').Path.Replace('\','/')
 $saved=$env:Path
 try {
   $env:Path="$dep/bin;C:\msys64\ucrt64\bin;"+$env:Path
   cmake.exe -S . -B build/phase0-native -G Ninja "-DCMAKE_MAKE_PROGRAM=$dep/bin/ninja.exe" -DCMAKE_C_COMPILER=C:/msys64/ucrt64/bin/gcc.exe -DCMAKE_CXX_COMPILER=C:/msys64/ucrt64/bin/g++.exe "-DCMAKE_PREFIX_PATH=$dep" "-DOPENSSL_ROOT_DIR=$dep" "-DOPENSSL_CRYPTO_LIBRARY=$dep/lib/libcrypto.dll.a" -DCMAKE_BUILD_TYPE=Release
   if($LASTEXITCODE -ne 0){throw 'Configure failed'}
   cmake.exe --build build/phase0-native --parallel 3
   if($LASTEXITCODE -ne 0){throw 'Build failed'}
   ctest.exe --test-dir build/phase0-native --output-on-failure
   if($LASTEXITCODE -ne 0){throw 'Tests failed'}
 } finally {$env:Path=$saved}
} finally {Pop-Location}
