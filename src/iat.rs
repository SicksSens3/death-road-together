//! Patching prog.exe's import table from inside the process: an imported function (by DLL and name)
//! gets pointed at ours. Used for the C runtime's clocks (time, clock, localtime), which don't go
//! through SDL. Returns the original so we can still call it.
use std::ffi::{c_char, c_void, CStr};

extern "system" {
    fn GetModuleHandleA(name: *const c_char) -> *mut c_void;
    fn VirtualProtect(addr: *mut c_void, size: usize, new: u32, old: *mut u32) -> i32;
}

const PAGE_READWRITE: u32 = 0x04;

unsafe fn rd32(p: *const u8) -> u32 { std::ptr::read_unaligned(p as *const u32) }

/// Point prog.exe's import of `dll!func` at `ours`. Some(original) if found and patched.
pub unsafe fn hook(dll: &str, func: &str, ours: usize) -> Option<usize> {
    let base = GetModuleHandleA(std::ptr::null()) as *const u8; // the exe
    if base.is_null() { return None; }
    let pe = base.add(rd32(base.add(0x3C)) as usize);
    let opt = pe.add(24);
    if std::ptr::read_unaligned(opt as *const u16) != 0x10B { return None; } // PE32: the game is 32-bit
    let imports = rd32(opt.add(96 + 8)) as usize;
    if imports == 0 { return None; }
    let mut desc = base.add(imports);
    loop {
        let (ilt, name, iat) = (rd32(desc), rd32(desc.add(12)), rd32(desc.add(16)));
        if name == 0 { return None; }
        let dname = CStr::from_ptr(base.add(name as usize) as *const c_char).to_string_lossy();
        if dname.eq_ignore_ascii_case(dll) {
            let mut i = 0usize;
            loop {
                let lookup = if ilt != 0 { ilt } else { iat } as usize;
                let by_name = rd32(base.add(lookup + 4 * i));
                if by_name == 0 { break; }
                if by_name & 0x8000_0000 == 0 {
                    let fname = CStr::from_ptr(base.add(by_name as usize + 2) as *const c_char).to_string_lossy();
                    if fname == func {
                        let slot = base.add(iat as usize + 4 * i) as *mut usize;
                        let mut old = 0u32;
                        VirtualProtect(slot as *mut c_void, 4, PAGE_READWRITE, &mut old);
                        let orig = *slot;
                        *slot = ours;
                        VirtualProtect(slot as *mut c_void, 4, old, &mut old);
                        return Some(orig);
                    }
                }
                i += 1;
            }
        }
        desc = desc.add(20);
    }
}
