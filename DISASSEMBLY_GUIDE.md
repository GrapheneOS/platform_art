# Disassembling Android Platform Code (`oatdump` & `dex2oat`)

This guide covers workflows for inspecting compiled Android platform code (boot
image, system server, apps) using `oatdump` and analyzing compiler decisions
using `dex2oat`.

## 1. Tools Overview

*   **`oatdump`**: Dumps the content of `.oat` (ELF) and `.vdex` files. Use this
    to inspect code that **has already been compiled** on the build server or
    device.
*   **`dex2oat` (and `dex2oatd`)**: The on-device compiler. Use this locally to
    **simulate compilation** with debug flags (like `--dump-cfg`) to understand
    *why* and *how* code is being compiled (or not).

## 2. Building and Running the Tools

Before using these tools on your host, you must build them from your local
checkout.

### 2.1. Building the Tools

Run the following command from the root of your Android tree:

```bash
m oatdump dex2oat
```

Other commonly used targets include:

*   **`m oatdumpd dex2oatd`**: Builds the **debug** versions of these tools.
    These are recommended for analysis as they contain additional assertions and
    detailed logging.
*   **`m build-art-host`**: A high-level target that builds most ART host tools,
    their dependencies (like ICU and TZData), and core boot images.

### 2.2. Running Binaries from Output Directory

After building, the binaries are located in the host output directory. You can
run them directly using their relative paths from the root of the checkout:

```bash
# General path format: ./out/host/linux-x86/bin/<tool_name>
./out/host/linux-x86/bin/oatdump --help
./out/host/linux-x86/bin/dex2oat --help
```

If you have initialized your environment using `lunch`, you can use the
`$ANDROID_HOST_OUT` environment variable:

```bash
$ANDROID_HOST_OUT/bin/oatdump --help
```

**Tip:** If you see errors related to missing shared libraries (`.so` files),
ensure your `LD_LIBRARY_PATH` includes the host library directory:

```bash
export LD_LIBRARY_PATH=$ANDROID_HOST_OUT/lib64:$LD_LIBRARY_PATH
```

## 3. Inspecting Compiled Code with `oatdump`

### Locating Files

*   **Host (Build Output):**
    *   OAT files: `$OUT/system/framework/<arch>/boot.oat`
    *   VDEX files: `$OUT/system/framework/<arch>/boot.vdex`
    *   *Note*: `$OUT` (e.g., `out/target/product/raven`) is set after running
        the `lunch` command. `<arch>` (e.g., `arm64`) is a placeholder for your
        specific build architecture.
    *   *Note*: On newer Android versions (Android 11+), core libraries
        (java.lang, java.util) are in the ART APEX:
        `$OUT/apex/com.android.art/javalib/<arch>/boot.oat`.
*   **Device:**
    *   Path: `/system/framework/<arch>/boot.oat` (and `.vdex`)
    *   *Note: `<arch>` is a placeholder for the device architecture (e.g.,
        `arm64`).*
    *   Note: On newer Android versions, some artifacts might be in
        `/data/dalvik-cache` if updated or compiled on-device.

### Workflow A: Running on Host

Run `oatdump` against the build artifacts. This is faster and allows using
standard linux tools (`grep`, `less`) easily.

```bash
# Setup environment
source build/envsetup.sh
lunch <your_target>  # e.g., lunch raven-userdebug

# Basic header dump (check compiler filter, etc.)
$ANDROID_HOST_OUT/bin/oatdump --oat-file=$OUT/system/framework/arm64/boot.oat --header-only

# Disassemble a specific class
# Note: "android.os.Looper" is in framework.jar (boot extension).
# For java.util.* (core-oj), check the ART APEX path.
$ANDROID_HOST_OUT/bin/oatdump --oat-file=$OUT/system/framework/arm64/boot.oat \
                              --class-filter=android.os.Looper
```

**Tip:** If you see "NO CODE", the method might not have been compiled
(interpreted only) or compiled in a different image (e.g., the app image vs boot
image).

### Workflow B: Running on Device

Useful if you don't have a matching local build or want to inspect the exact
state of a running device.

```bash
# Shell into device
# Note: 'adb root' requires a userdebug or eng build.
adb root && adb shell

# Dump to a file (recommended for large outputs)
oatdump --oat-file=/system/framework/arm64/boot.oat \
        --class-filter=android.os.Looper > /data/local/tmp/dump.txt

# Exit and pull
exit
adb pull /data/local/tmp/dump.txt
```

### Filtering Output

*   `--class-filter=<package.Class>`: Dumps only the specified class.
*   `--method-filter=<method_name>`: Dumps only methods with this name (e.g.,
    `get`).
*   `--no-disassemble`: Skips native code disassembly (useful for just checking
    OAT/Dex structure).
*   `--header-only`: Just the file header (checksums, key-value store,
    compiler-filter).

## 4. Analyzing Compiler Decisions with `dex2oat`

If `oatdump` shows "NO CODE" or suboptimal code, you can use `dex2oat` to
**recompile** the DEX file locally with verbose logging or CFG dumping.

### Workflow: Generating Control Flow Graphs (CFG)

The `--dump-cfg` flag generates a `.cfg` file that can be visualized using tools
like **c1visualizer** or **IR Hydra**. This shows the Intermediate
Representation (IR) at each compilation pass (inlining, constant folding,
register allocation, etc.).

1.  **Locate the Input DEX/JAR:**

    *   Example:
        `out/soong/.intermediates/libcore/core-oj/android_common/aligned/core-oj.jar`

2.  **Run `dex2oatd` (Debug Version):** Use `dex2oatd` (debug build) for better
    assertions and logging. Note that manually running `dex2oat` often requires
    specifying the boot class path if the code has dependencies.

    ```bash
    # Output file for the CFG
    CFG_OUTPUT=output.cfg

    $ANDROID_HOST_OUT/bin/dex2oatd \
      --dex-file=out/soong/.intermediates/libcore/core-oj/android_common/aligned/core-oj.jar \
      --oat-file=/dev/null \
      --boot-image=$OUT/system/framework/arm64/boot.art \
      --instruction-set=arm64 \
      --compiler-filter=speed \
      --dump-cfg=$CFG_OUTPUT \
      --verbose-methods=ArrayList.add,ArrayList.addAll
    ```

    *Note: If the compilation fails due to missing dependencies, you may need to
    provide `--boot-image` (e.g.,
    `--boot-image=$OUT/system/framework/arm64/boot.art`) or a full
    `--class-loader-context`.*

3.  **Analyze:**

    *   Open `output.cfg` in **c1visualizer** or **IR Hydra**.
    *   Look for passes like `Inliner` to see if a method was inlined or
        rejected (and why).

## 5. Understanding Compiler Passes and Optimizations

By analyzing the CFG generated by `dex2oat` (using `--dump-cfg`), you can see
how the compiler transforms the Intermediate Representation (IR) through various
optimization passes.

This section highlights how to recognize successful optimizations and understand
why some optimizations fail to apply, using practical examples.

### 5.1. Reading ART IR

Before looking at the examples, it is helpful to understand some basic
conventions of ART IR:

*   **SSA Variables**: Symbols like `i6`, `l11`, `z13` are SSA variables. The
    prefix letter indicates the type:
    *   `z`: Boolean (represents Java `boolean` / `Z`)
    *   `b`: Int8 (represents Java `byte` / `B`)
    *   `c`: Uint16 (represents Java `char` / `C`)
    *   `s`: Int16 (represents Java `short` / `S`)
    *   `i`: Int32 (represents Java `int` / `I`, or boolean constants `0`/`1`)
    *   `j`: Int64 (represents Java `long` / `J`)
    *   `f`: Float32 (represents Java `float` / `F`)
    *   `d`: Float64 (represents Java `double` / `D`)
    *   `l`: Reference (represents Java object reference / `L`)
    *   `v`: Void (represents `void` / `V`)
*   **Operands**: The bracketed list following an instruction (e.g., `[l11,
    i6]`) contains the input operands for that instruction.
*   **Phi Nodes**: Instructions like `i6 Phi [i4, i23]` are used in SSA form to
    merge different values of a variable coming from different control flow
    paths (e.g., loop entry vs. loop back-edge).
*   **The Environment (`env:[...]`)**: Many instructions contain an `env` field
    (e.g., `env:[[i6,i7,_,l0,l1]]`). This represents the mapping of Java local
    variables and stack values at that bytecode instruction.
*   **Metadata**: Fields like `dex_pc`, `block`, and loop info (`loop:B2`) help
    map the IR back to the original bytecode and control flow structure.

### 5.2. Example: Bounds Check Elimination (BCE)

BCE attempts to remove redundant array bounds checks if it can prove the index
is always within bounds.

[See this example on Compiler Explorer](https://godbolt.org/z/W1oY7n7M7)

#### Example Code

```java
public int bceSuccess(int[] arr) {
    int sum = 0;
    for (int i = 0; i < arr.length; i++) {
        sum += arr[i]; // Bounds check should be eliminated.
    }
    return sum;
}

public int bceFailure(int[] arr, int[] indices) {
    int sum = 0;
    for (int i = 0; i < indices.length; i++) {
        sum += arr[indices[i]]; // Bounds check on 'arr' cannot be eliminated.
    }
    return sum;
}
```

#### CFG Analysis

In the initial `builder (after)` pass, the compiler inserts `BoundsCheck`
instructions for all array accesses.

*   **BCE Success (`bceSuccess`)**: Compare the loop body block (typically `B3`)
    in **`BCE (before)`** vs **`BCE (after)`**:

    *   **`BCE (before)`**: `ArrayGet` uses the result of a `BoundsCheck`
        (`i19`):

        ```
        i19 BoundsCheck [i6,i12] ...
        i20 ArrayGet [l11,i19] ...
        ```

    *   **`BCE (after)`**: The `BoundsCheck` is eliminated, and `ArrayGet`
        directly uses the loop index `i6`:

        ```
        i20 ArrayGet [l11,i6] ...
        ```

*   **BCE Failure (`bceFailure`)**: In this method, we have two array accesses
    in the loop: `indices[i]` and `arr[indices[i]]`.

    *   For `indices[i]`, the compiler can prove `i` is in bounds because the
        loop condition is `i < indices.length`. The bounds check for `indices`
        is successfully eliminated.
    *   For `arr[indices[i]]`, the index comes from the contents of the
        `indices` array. Since the compiler cannot statically know what values
        are stored in `indices`, it cannot prove they are within the bounds of
        `arr`, and keeps the bounds check. This is the correct and desired
        behavior, because the code should throw `ArrayIndexOutOfBoundsException`
        at runtime if it's given invalid indices to look up in `arr`.

    In the **`BCE (after)`** pass, the bounds check for `arr` (`i25`) remains in
    the loop body block `B3`:

    ```
    i22 ArrayGet [l13,i7] ...      ; Get index from indices[i] (no bounds check)
    ...
    i25 BoundsCheck [i22,i24] ...  ; Bounds check index against arr.length
    i26 ArrayGet [l23,i25] ...      ; Load from arr
    ```

### 5.3. Example: Inlining

Inlining replaces a method call with the body of the callee.

[See this example on Compiler Explorer](https://godbolt.org/z/GTsEa9erT)

#### Example Code

```java
private int add(int a, int b) {
    return a + b;
}

public int inlineSuccess(int x) {
    return add(x, 42); // Should be inlined.
}

public interface Validator {
    boolean isValid(int value);
}

// If 'v' has multiple implementations (polymorphic call site):
public int inlineFailure(Validator v, int value) {
    if (v.isValid(value)) { // Might fail to inline.
        return value;
    }
    return 0;
}
```

#### CFG Analysis

*   **Inlining Success (`inlineSuccess`)**:

    *   **`inliner (before)`**: Shows an invoke instruction calling `add`:

        ```
        i5 InvokeStaticOrDirect [l0,i1,i4] ... method_name:my.test.OptExamples.add
        ```

    *   **`inliner (after)`**: The invoke is replaced by the body of `add` (an
        `Add` instruction):

        ```
        i12 Add [i1,i4] ...
        ```

*   **Inlining Failure (`inlineFailure`)**:

    *   In both **`inliner (before)`** and **`inliner (after)`**, the
        `InvokeInterface` instruction remains:

        ```
        z6 InvokeInterface [l5,i2] ... method_name:my.test.OptExamples$Validator.isValid
        ```

        Because the call site is polymorphic (multiple possible implementations
        of `Validator`), the compiler cannot determine the target method at
        compile time and must keep the interface call.

### 5.4. Example: Scalar Replacement in Load-Store Elimination (LSE)

Load-Store Elimination (LSE) attempts to eliminate unnecessary heap allocations
by proving that an object does not escape the method it is allocated in. It
replaces the object fields with local scalar variables.

[See this example on Compiler Explorer](https://godbolt.org/z/hxdeqbGbb)

#### Example Code

```java
class Point {
    int x, y;
    public Point(int x, int y) { this.x = x; this.y = y; }
}

public int lseSuccess(int dx, int dy) {
    Point p = new Point(dx, dy); // Allocation should be eliminated.
    return p.x * p.y;
}
```

#### CFG Analysis

*   **`load_store_elimination (before)`**: The compiler allocates the `Point`
    object and sets/gets its fields:

    ```
    l8 NewInstance ...                ; Allocate Point
    ConstructorFence [l8] ...
    InstanceFieldSet [l8,i1] ...     ; p.x = dx (i1)
    InstanceFieldSet [l8,i2] ...     ; p.y = dy (i2)
    i11 InstanceFieldGet [l8] ...     ; Read p.x
    i12 InstanceFieldGet [l8] ...     ; Read p.y
    i13 Mul [i11,i12] ...             ; p.x * p.y
    ```

*   **`load_store_elimination (after)`**: The allocation and field operations
    are completely eliminated. The multiplication directly uses the method
    parameters `dx` (`i1`) and `dy` (`i2`):

    ```
    i13 Mul [i1,i2] ...               ; dx * dy
    ```

### 5.5. Example: Dead Code Elimination (DCE)

DCE removes code that cannot be reached or has no effect on the program
execution. This often happens after other passes (like inlining) simplify
expressions to constants.

[See this example on Compiler Explorer](https://godbolt.org/z/TK5Prn4Yv)

#### Example Code

```java
class OtherClass {
    public static boolean isDebug() { return false; }
}

public int dceSuccess(int val) {
    if (OtherClass.isDebug()) {
        val = val * 2; // Dead code after inlining
    }
    return val + 1;
}
```

#### CFG Analysis

*   **`inliner (after)`**: After `OtherClass.isDebug()` is inlined, its return
    value is replaced by the constant `false` (`0`), and the `If` instruction
    checks this constant:

    ```
    i22 IntConstant 0 ...
    ...
    If [i22] ...                  ; Branch condition is constant false
    ```

    At this stage, the block containing the multiplication (`val * 2`) still
    exists in the graph.

*   **`dead_code_elimination$after_inlining (after)`**: The DCE pass identifies
    that the `If` condition is always false. It removes the conditional branch,
    deletes the unreachable block containing the multiplication, and simplifies
    the control flow to a direct path:

    ```
    i17 Add [i2,i16] ...          ; val + 1
    Return [i17] ...
    ```

### 5.6. Example: Loop Vectorization (SIMD)

The loop optimizer can convert scalar operations inside a loop into parallel
vector operations (SIMD) using hardware features like ARM NEON or x86 SSE/AVX.

[See this example on Compiler Explorer](https://godbolt.org/z/8odKqKP1G)

#### Example Code

```java
public void vectorizationSuccess(int[] a, int[] b, int[] c) {
    for (int i = 0; i < a.length; i++) {
        a[i] = b[i] + c[i]; // Should be vectorized.
    }
}

public void vectorizationFailure(int[] a, int[] b) {
    for (int i = 1; i < a.length; i++) {
        a[i] = a[i - 1] + b[i]; // Loop-carried dependency prevents vectorization.
    }
}
```

#### CFG Analysis

*   **Vectorization Success (`vectorizationSuccess`)**: Compare the loop body in
    **`loop_optimization (before)`** vs **`loop_optimization (after)`**:

    *   **`loop_optimization (before)`**: Standard scalar operations:

        ```
        i23 ArrayGet [l2,i8] ...       ; Load b[i]
        i27 ArrayGet [l3,i8] ...       ; Load c[i]
        i28 Add [i23,i27] ...          ; b[i] + c[i]
        ArraySet [l14,i8,i28] ...      ; Store to a[i]
        ```

    *   **`loop_optimization (after)`**: The compiler generates a vectorized
        loop body (operating on vectors of 4 elements in this x86_64 example):

        ```
        d73 VecLoad [l2,i70] ...       ; Load 4 elements from b
        d74 VecLoad [l3,i70] ...       ; Load 4 elements from c
        d75 VecAdd [d73,d74] ...       ; Vector add
        VecStore [l14,i70,d75] ...     ; Vector store to a
        ```

        It also generates a scalar "cleanup" loop after this block to handle
        remaining elements that do not fit into vector iterations.

*   **Vectorization Failure (`vectorizationFailure`)**: In both
    **`loop_optimization (before)`** and **`loop_optimization (after)`**, the
    loop body remains scalar:

    ```
    i19 Add [i7,i18] ...           ; i - 1
    i23 ArrayGet [l12,i19] ...     ; Load a[i-1]
    i27 ArrayGet [l2,i7] ...       ; Load b[i]
    i28 Add [i23,i27] ...          ; a[i-1] + b[i]
    ArraySet [l12,i7,i28] ...      ; Store to a[i]
    ```

    The compiler cannot vectorize this loop because of the loop-carried
    dependency (`a[i]` depends on `a[i-1]` from the previous iteration), which
    requires sequential execution.

### 5.7. Example: Global Value Numbering (GVN)

GVN detects redundant computations (like loading the same field multiple times
without modifications in between) and replaces them with a single value.

[See this example on Compiler Explorer](https://godbolt.org/z/Mev5zeodP)

#### Example Code

```java
public int field;
public int gvnSuccess(GvnExamples obj) {
    int a = obj.field;
    int b = obj.field; // GVN should fold this to 'a'
    return a + b;
}
```

#### CFG Analysis

*   **`GVN (before)`**: The compiler performs two separate field loads, each
    preceded by a null check:

    ```
    l4 NullCheck [l1] ...
    i5 InstanceFieldGet [l4] ...      ; Load obj.field (first time)
    l6 NullCheck [l1] ...             ; Redundant NullCheck
    i7 InstanceFieldGet [l6] ...      ; Load obj.field (second time)
    i8 Add [i5,i7] ...                ; a + b
    ```

*   **`GVN (after)`**: The redundant null check and the second field load are
    eliminated. The addition directly uses the result of the first load (`i5`)
    twice:

    ```
    l4 NullCheck [l1] ...
    i5 InstanceFieldGet [l4] ...      ; Load obj.field (only once)
    i8 Add [i5,i5] ...                ; a + a
    ```

## 6. Common Recipes

### Check "Why wasn't this method inlined?"

1.  Verify with `oatdump` that it is indeed a call (`bl`/`blr`) and not inlined
    code.
2.  Use the `dex2oat` CFG workflow above.
3.  In the visualization tool (e.g., **c1visualizer**), find the `Inliner` pass.
4.  Look for the call site. The graph or side-panel usually logs failure reasons
    (e.g., "recursive", "too big", "cold", "always throws").

### Check "Is this method compiled hot?"

1.  Run `oatdump --header-only` to check the global `compiler-filter`.
    *   `verify`: No compilation (interpreter/JIT only).
    *   `speed-profile`: Profile-guided compilation.
    *   `speed`: AOT compiled.
2.  If `speed-profile`, dump the method.
    *   If `NO CODE`, it wasn't hot enough in the profile.
    *   If code exists, it was profiled as hot.

### Disassembling System Server

The System Server contains most of the core Android services (ActivityManager,
WindowManager, etc.).

```bash
# On device
adb shell oatdump --oat-file=/system/framework/oat/arm64/services.odex \
                  --boot-image=/system/framework/boot.art \
                  --class-filter=com.android.server.am.ActivityManagerService
```

**Important:** When dumping `.odex` or app `.oat` files, you often must provide
`--boot-image` so `oatdump` can resolve dependencies (like base classes or
methods in the boot classpath) to disassemble the code correctly.

### Disassembling Application Code

For installed APKs:

1.  Find the base.odex/vdex:

    ```bash
    adb shell pm path com.example.app
    ```

    (Usually in `/data/app/.../oat/arm64/`).

    *Note*: The command output starts with `package:`. You must remove this
    prefix when using the path.

2.  Run `oatdump`:

    ```bash
    bash adb shell oatdump --oat-file=/data/app/.../base.odex
    ```

## 7. ARM64 Disassembly Guide

This section provides a brief overview of the ARM64 architecture specifics
relevant when disassembling code compiled by `dex2oat`.

### 7.1 Registers

ART uses the standard ARM64 register set, but reserves some registers for
special purposes.

*   **General Purpose Registers (GPRs):** `x0`-`x30` (64-bit) and `w0`-`w30`
    (32-bit).

    *   `x29` (`fp`): Frame Pointer.
    *   `x30` (`lr`): Link Register (Return Address).

*   `xzr`/`wzr`: The zero register.

*   `sp`: Stack Pointer.

*   **Special & ART-Managed Registers:**

    *   `x0`: Used to pass the `ArtMethod*` pointer to a called method. For
        `@CriticalNative` JNI calls, it's used as a regular argument register.
        It also holds the return value for methods returning references or
        integral types up to 64 bits.
    *   `x15`: Used to pass the hidden argument (the interface method) for
        `invoke-interface` calls.
    *   `x16` (`ip0`), `x17` (`ip1`): Intra-procedural call scratch registers.
        Not guaranteed to be preserved across calls.
    *   `x19` (`tr`): The Thread Register, holds a pointer to the current
        `art::Thread` object. It is callee-saved.
    *   `x20` (`mr`): The Marking Register, used by the Baker read barrier for
        GC. It holds `Thread::Current()->IsGcMarking()`. It is callee-saved.
    *   `x21`: Used for implicit suspend checks. `x21` points to a memory
        location that normally contains a pointer to itself. When a suspend is
        requested, this pointer is set to null. The first `ldr x21, [x21]` will
        then load null into `x21`, and the second such instruction will trap. It
        is callee-saved.

### 7.2 Calling Convention (Managed)

ART uses a custom calling convention for `dex2oat` compiled managed code.

*   **Argument Passing:**

    *   The `ArtMethod*` of the callee is passed in `x0`.
    *   The first integral/reference arguments are passed in registers `x1`
        through `x7`. For instance methods, `x1` holds the `this` reference, and
        subsequent arguments are passed in `x2`, `x3`, etc. For static methods,
        the arguments start directly in `x1`.
    *   The first 8 floating-point arguments are passed in registers `d0`
        through `d7`.
    *   Any remaining arguments are passed on the stack.

*   **Return Values:**

    *   **Integral/Reference:** `w0` (32-bit) or `x0` (64-bit).
    *   **Floating-Point:** `s0` (32-bit float) or `d0` (64-bit double).

*   **Callee-Saved Registers:**

    *   Core registers: `x19` through `x28`, `x29` (`fp`), `x30` (`lr`). Note
        that `x19`, `x20`, and `x21` have special roles in ART.
    *   FP registers: `d8` through `d15`.

*   **Stack Layout:**

    *   The stack grows downwards.
    *   `sp[0]` holds the `ArtMethod*` of the current method.
    *   The compiler may perform a stack overflow check at the beginning of the
        method prologue:

        ```asm
        sub x16, sp, #0x2000
        ldr wzr, [x16]
        ```

### 7.3 Common Code Patterns

When inspecting disassembly, you will frequently encounter these patterns. The
following examples are based on compiling the code below:

[See this example on Compiler Explorer](https://godbolt.org/z/v4EGx41vT)

```java
class AnotherClass {
    public static int static_field;
}

class AllPatternsExample {
    public int instance_field;

    public static void demonstratePatterns(AllPatternsExample obj, Object[] array, Object lock) {
        // Pattern: Implicit Null Check
        int x = obj.instance_field;

        // Pattern: Class Initialization Check
        AnotherClass.static_field = x;

        // Pattern: Suspend Check and Write Barrier
        for (int i = 0; i < array.length; i++) {
            array[i] = lock;
        }

        // Pattern: Explicit Null Check (principle)
        synchronized (lock) {
            lock.hashCode();
        }
    }
}
```

*   **Implicit Null Pointer Checks:** The `ldr` instruction to access
    `obj.instance_field` also serves as the null check. If `x1` (holding `obj`)
    is null, the load will fault. The runtime will trap the fault and throw a
    `NullPointerException`.

    ```java
    int x = obj.instance_field;
    ```

    ```asm
    ; x1 holds 'obj', the first argument to demonstratePatterns()
    ldr w0, [x1, #8]  ; This load acts as the null check
    ```

    Note that if `x1` is `null` then the attempted load above will be done from
    the address 8, since the `ldr` is reading from `x1` with an offset of `#8`.
    But this is still within the null guard page, and will be trapped and
    handled in the same way as dereferencing a null pointer would.

*   **Class Initialization Checks:** Before storing to
    `AnotherClass.static_field`, the code loads the class's status and branches
    to a slow path if it's not yet initialized.

    ```java
    AnotherClass.static_field = x;
    ```

    ```asm
    ; x1 holds a pointer to the AnotherClass java.lang.Class object
    ldrb w16, [x1, #107]             ; Load Class->status byte
    cmp w16, #0xf0                   ; Compare with visibly initialized state
    b.lo .Lslow_path_for_clinit      ; Branch if not visibly initialized
    str w0, [x1, #208]               ; Store to static field
    ```

*   **Suspend Checks:** On the back-edge of a loop, the compiler inserts a check
    to allow the GC to suspend the thread. This is often an implicit check using
    a load from `x21`.

    ```java
    for (int i = 0; i < array.length; i++) { ... }
    ```

    ```asm
    ; Inside the loop, right before branching back to the header
    add w23, w23, #0x1                ; i++
    ldr x21, [x21]                    ; Implicit suspend check
    b .Lloop_header                   ; Branch to loop header
    ```

*   **Write Barriers (Card Marking):** When storing a reference into an array
    (`array[i] = lock`), the compiler emits a write barrier to inform the GC.
    This involves marking a "card" in the card table as dirty.

    ```java
    array[i] = lock;
    ```

    ```asm
    ; x19=tr, x2=array, x3=lock, x23=i
    ldr x16, [x19, #144]              ; Load card table address from Thread
    lsr w17, w2, #10                  ; Get card index for 'array'
    strb w16, [x16, x17]              ; Mark card as dirty
    add w16, w2, #0xc                 ; Calculate array data start
    str w3, [x16, x23, lsl #2]        ; The actual store into the array
    ```

*   **Virtual Method Invocation** A virtual call involves loading the object's
    class, finding the target method in the class's virtual method table
    (vtable), loading the method's entry point, and finally branching to it.

    ```java
    lock.hashCode();
    ```

    ```asm
    ; x1 holds 'lock', which is the 'this' for the instance method call.
    ldr w0, [x1]                     ; w0 = lock->klass_
    ldr x0, [x0, #152]               ; x0 = klass->vtable[hashCode_index] (ArtMethod*)
    ldr lr, [x0, #24]                ; lr = ArtMethod->EntryPointFromQuickCompiledCode
    blr lr                           ; Call the method
    ```

*   **Interface Method Invocation** An interface call uses the Interface Method
    Table (IMT) to find the target method. It is similar to a virtual call, but
    it also passes the target interface method in `x15` as a hidden argument.
    This hidden argument is used by the `art_quick_imt_conflict_trampoline` if
    the IMT slot contains a conflict marker instead of a direct method pointer.

    ```java
    interface Greeter { void greet(); }
    void callGreet(Greeter g) {
        g.greet();
    }
    ```

    ```asm
    ; x1 holds 'g', the 'this' for the interface method call.
    ; x15 holds the Greeter.greet ArtMethod* (hidden argument).
    ldr w0, [x1]                         ; w0 = g->klass_
    ldr x0, [x0, #<ImtPtr_offset>]       ; x0 = klass->ImtPtr
    ldr x0, [x0, #<IMT_slot_offset>]     ; x0 = ImtPtr[slot_index] (resolved ArtMethod* or conflict trampoline)
    ldr lr, [x0, #24]                    ; lr = ArtMethod->EntryPointFromQuickCompiledCode
    blr lr                               ; Call the method
    ```
