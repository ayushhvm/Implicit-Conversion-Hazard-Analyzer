# 🚀 Implicit Conversion Hazard Analyzer (C/C++)

A Clang-based static analysis tool that detects risky implicit type conversions in C/C++ code and classifies them based on context.

---

# 📌 What this project does

C/C++ allows implicit conversions like:

int x = 3.7;

This is valid, but:
- Loses precision
- Can cause logical bugs

This tool:
- Detects implicit conversions
- Understands where they occur
- Assigns risk levels (HIGH / MEDIUM / LOW)
- Suggests fixes

---

# ✨ Features

- Detects implicit conversions using Clang AST
- Context-aware analysis:
  - Loop conditions
  - If conditions
  - Assignments
  - Function arguments
- Risk classification:
  - HIGH
  - MEDIUM
  - LOW
- Fix suggestions
- Filters system library noise

---

# ⚙️ SETUP INSTRUCTIONS (STEP-BY-STEP)

## 🧱 Step 1: Install WSL (Windows users only)

Open PowerShell as Administrator and run:

wsl --install

Restart your system.

---

## 🧱 Step 2: Open Ubuntu

- Search "Ubuntu" in Start Menu
- Open it
- Set username and password

---

## 🧱 Step 3: Update system

sudo apt update  
sudo apt upgrade -y  

---

## 🧱 Step 4: Install dependencies

sudo apt install clang llvm libclang-dev cmake build-essential git -y

---

## 🧱 Step 5: Verify installation

clang++ --version

---

# 📦 CLONE THE PROJECT

git clone https://github.com/YOUR_USERNAME/Implicit-Conversion-Analyzer.git  
cd Implicit-Conversion-Analyzer  

---

# 🏗️ BUILD THE PROJECT

mkdir build  
cd build  
cmake ..  
make  

Expected output:
[100%] Built target analyzer

---

# ▶️ RUN THE ANALYZER

IMPORTANT: Run from project root directory (not inside build)

cd ..

./build/analyzer test.cpp -- -std=c++17

---

# 🧪 EXAMPLE INPUT (test.cpp)

```cpp
#include <stdio.h>

int main() {
    double limit = 4.8;

    // HIGH RISK
    for (int i = 0; i < limit; i++) {
        printf("%d\n", i);
    }

    // MEDIUM RISK
    double val = 3.2;
    if (val) {}

    // MEDIUM RISK
    int x = 3.7;

    return 0;
}
