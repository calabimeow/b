include "win32a.inc"

F.char:
    push ebp
    mov ebp, esp

    mov eax, [ebp + 8]
    mov ecx, [ebp + 12]
    movzx eax, byte [eax + ecx]

    pop ebp
    ret

F.lchar:
    push ebp
    mov ebp, esp

    mov eax, [ebp + 8]
    mov ecx, [ebp + 12]
    mov edx, [ebp + 16]
    mov [eax + ecx], dl

    pop ebp
    ret

F.putchar:
    push ebp
    mov ebp, esp
    sub esp, 8

    cmp dword [__stdout__], 0
    jne .skip
    invoke GetStdHandle, STD_OUTPUT_HANDLE
    mov [__stdout__], eax
    .skip:

    mov eax, [ebp + 8]
    mov [ebp - 8], eax
    lea eax, [ebp - 8]
    mov esi, eax
    push eax
    xor ecx, ecx
    .inc:
        lodsb
        inc ecx
        cmp al, 0
        jne .inc
    pop eax
    dec ecx

    invoke WriteFile, [__stdout__], eax, ecx, 0, 0

    mov esp, ebp
    pop ebp
    ret

F.putstr:
    push ebp
    mov ebp, esp

    mov esi, [ebp + 8]
    xor ecx, ecx
    .inc:
        lodsb
        inc ecx
        cmp al, 0
        jne .inc
    dec ecx

    cmp dword [__stdout__], 0
    jne .write
    invoke GetStdHandle, STD_OUTPUT_HANDLE
    mov [__stdout__], eax
    .write:
        invoke WriteFile, [__stdout__], [ebp + 8], ecx, 0, 0

    mov esp, ebp
    pop ebp
    ret

F.open:
    push ebp
    mov ebp, esp

    mov esi, [ebp + 8]
    xor ecx, ecx
    .inc:
        lodsb
        inc ecx
        cmp al, 0
        jne .inc
    dec ecx

    mov ebx, GENERIC_READ
    cmp dword [ebp + 12], 0
    jne .read
    mov ebx, GENERIC_WRITE

    .read:
        invoke CreateFile, [ebp + 8], ebx, 0, 0, \
            OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, 0

    mov esp, ebp
    pop ebp
    ret

F.creat:
    push ebp
    mov ebp, esp

    mov esi, [ebp + 8]
    xor ecx, ecx
    .inc:
        lodsb
        inc ecx
        cmp al, 0
        jne .inc
    dec ecx

    mov ebx, GENERIC_READ
    cmp dword [ebp + 12], 0
    jne .read
    mov ebx, GENERIC_WRITE

    .read:
        invoke CreateFile, [ebp + 8], ebx, 0, 0, \
            CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0

    mov esp, ebp
    pop ebp
    ret

F.close:
    push ebp
    mov ebp, esp

    invoke CloseHandle, ebp + 8

    mov esp, ebp
    pop ebp
    ret

F.makdir:
    push ebp
    mov ebp, esp

    invoke CreateDirectoryA, [ebp + 8], 0

    mov esp, ebp
    pop ebp
    ret

F.read:
    push ebp
    mov ebp, esp

    invoke ReadFile, ebp + 8, ebp + 12, ebp + 16, eax, NULL

    mov esp, ebp
    pop ebp
    ret

F.write:
    push ebp
    mov ebp, esp

    invoke WriteFile, ebp + 8, ebp + 12, ebp + 16, eax, NULL

    mov esp, ebp
    pop ebp
    ret

__stdout__ dd 0
