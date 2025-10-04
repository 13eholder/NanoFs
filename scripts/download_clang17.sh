#!/bin/sh

# Install prerequisites
sudo apt update
sudo apt install software-properties-common wget

# Add LLVM repository
wget -O - https://apt.llvm.org/llvm-snapshot.gpg.key | sudo apt-key add -
sudo add-apt-repository "deb http://apt.llvm.org/$(lsb_release -cs)/ llvm-toolchain-$(lsb_release -cs)-17 main"
sudo add-apt-repository "deb-src http://apt.llvm.org/$(lsb_release -cs)/ llvm-toolchain-$(lsb_release -cs)-17 main"

# Update and install
sudo apt update
sudo apt install clang-17 clang-tools-17 clang-17-doc libc++-17-dev libc++abi-17-dev clang-format-17 clangd-17 clang-tidy-17 libclang-17-dev libclang-rt-17-dev