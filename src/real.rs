//! The real SDL2 (SDL2_real.dll): loaded once, the functions we wrap looked up by name.
use std::ffi::{c_char, c_void, CStr};
use std::sync::OnceLock;

extern "system" {
    fn LoadLibraryA(name: *const c_char) -> *mut c_void;
    fn GetProcAddress(module: *mut c_void, name: *const c_char) -> *mut c_void;
}

pub struct Real {
    pub poll_event: unsafe extern "C" fn(*mut u8) -> i32,
    pub swap_window: unsafe extern "C" fn(*mut c_void),
    pub get_ticks: unsafe extern "C" fn() -> u32,
    pub num_joysticks: unsafe extern "C" fn() -> i32,
    pub is_game_controller: unsafe extern "C" fn(i32) -> i32,
    pub gc_open: unsafe extern "C" fn(i32) -> *mut c_void,
    pub gc_close: unsafe extern "C" fn(*mut c_void),
    pub gc_get_attached: unsafe extern "C" fn(*mut c_void) -> i32,
    pub gc_get_axis: unsafe extern "C" fn(*mut c_void, i32) -> i16,
    pub gc_get_joystick: unsafe extern "C" fn(*mut c_void) -> *mut c_void,
    pub joy_instance_id: unsafe extern "C" fn(*mut c_void) -> i32,
    pub joy_name: unsafe extern "C" fn(*mut c_void) -> *const c_char,
    pub joy_get_attached: unsafe extern "C" fn(*mut c_void) -> i32,
    pub joy_num_axes: unsafe extern "C" fn(*mut c_void) -> i32,
    pub joy_num_buttons: unsafe extern "C" fn(*mut c_void) -> i32,
    pub joy_get_axis: unsafe extern "C" fn(*mut c_void, i32) -> i16,
    pub joy_open: unsafe extern "C" fn(i32) -> *mut c_void,
    pub joy_close: unsafe extern "C" fn(*mut c_void),
}

static REAL: OnceLock<Real> = OnceLock::new();

unsafe fn sym<T: Copy>(lib: *mut c_void, name: &CStr) -> T {
    let p = GetProcAddress(lib, name.as_ptr());
    if p.is_null() {
        crate::log::line(&format!("FATAL: SDL2_real.dll has no {:?}", name));
        std::process::abort();
    }
    std::mem::transmute_copy(&p)
}

pub fn get() -> &'static Real {
    REAL.get_or_init(|| unsafe {
        let lib = LoadLibraryA(c"SDL2_real.dll".as_ptr());
        if lib.is_null() {
            crate::log::line("FATAL: couldn't load SDL2_real.dll (the original SDL2.dll, renamed)");
            std::process::abort();
        }
        crate::log::line("loaded SDL2_real.dll");
        Real {
            poll_event: sym(lib, c"SDL_PollEvent"),
            swap_window: sym(lib, c"SDL_GL_SwapWindow"),
            get_ticks: sym(lib, c"SDL_GetTicks"),
            num_joysticks: sym(lib, c"SDL_NumJoysticks"),
            is_game_controller: sym(lib, c"SDL_IsGameController"),
            gc_open: sym(lib, c"SDL_GameControllerOpen"),
            gc_close: sym(lib, c"SDL_GameControllerClose"),
            gc_get_attached: sym(lib, c"SDL_GameControllerGetAttached"),
            gc_get_axis: sym(lib, c"SDL_GameControllerGetAxis"),
            gc_get_joystick: sym(lib, c"SDL_GameControllerGetJoystick"),
            joy_instance_id: sym(lib, c"SDL_JoystickInstanceID"),
            joy_name: sym(lib, c"SDL_JoystickName"),
            joy_get_attached: sym(lib, c"SDL_JoystickGetAttached"),
            joy_num_axes: sym(lib, c"SDL_JoystickNumAxes"),
            joy_num_buttons: sym(lib, c"SDL_JoystickNumButtons"),
            joy_get_axis: sym(lib, c"SDL_JoystickGetAxis"),
            joy_open: sym(lib, c"SDL_JoystickOpen"),
            joy_close: sym(lib, c"SDL_JoystickClose"),
        }
    })
}
