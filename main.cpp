name: Build PS4 PKG

on:
  push:
    branches: [ "main" ]
  workflow_dispatch:

jobs:
  build:
    runs-on: ubuntu-latest
    steps:
      - name: Checkout code
        uses: actions/checkout@v4

      - name: Setup OpenOrbis PS4 Toolchain
        run: |
          wget https://github.com
          mkdir -p /opt/OpenOrbis-PS4-Toolchain
          tar -xzf OpenOrbis-PS4-Toolchain-v0.5.3.tar.gz -C /opt/OpenOrbis-PS4-Toolchain
          echo "OO_PS4_TOOLCHAIN=/opt/OpenOrbis-PS4-Toolchain" >> $GITHUB_ENV

      - name: Copy Sample Template & Build
        run: |
          cp -r /opt/OpenOrbis-PS4-Toolchain/samples/hello_world ./build_project
          cp main.cpp ./build_project/hello_world/main.cpp
          sed -i 's/-lSceLibcInternal/-lSceLibcInternal -lScePad -lSceUserService/g' ./build_project/hello_world/Makefile
          cd ./build_project/hello_world
          make

      - name: Upload Compiled PKG
        uses: actions/upload-artifact@v4
        with:
          name: PS4-Rainbow-LED
          path: ./build_project/hello_world/*.pkg
