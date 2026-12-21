#!/bin/bash

g++ -Wall -std=c++17 main.cpp -o bin/main

if [ $? -eq 0 ]; then
    bin/main
else
    echo "Compilation failed."
fi
