#if defined(SOKOL_IMPL) && !defined(SOKOL_GFX_EXT_SYNC_IMPL)
#define SOKOL_GFX_EXT_SYNC_IMPL
#endif
#ifndef SOKOL_GFX_EXT_SYNC_INCLUDED
/*
    sokol_gfx_ext_sync.h -- graphics API synchronization utilities extension

    Provides GPU synchronization utilities for sokol_gfx.

    Do this:
        #define SOKOL_IMPL or
        #define SOKOL_GFX_EXT_SYNC_IMPL
    before you include this file in *one* C or C++ file to create the
    implementation.

    In the same place define one of the following to select the rendering
    backend:
        #define SOKOL_GLCORE
        #define SOKOL_GLES3
        #define SOKOL_METAL
        #define SOKOL_VULKAN
*/
#define SOKOL_GFX_EXT_SYNC_INCLUDED (1)

#if !defined(SOKOL_GFX_INCLUDED)
#error "Please include sokol_gfx.h before sokol_gfx_ext_sync.h"
#endif

#ifdef __cplusplus
extern "C" {
#endif

/*
    sgext_commit_and_wait

    Commit the current command buffer and wait for GPU to complete all work.

    This is a blocking operation that ensures all GPU commands have finished
    executing before returning.
*/
SOKOL_GFX_API_DECL void sgext_commit_and_wait(void);

/*
    sgext_wait_for_gpu

    Waits for all pending GPU work on the sokol command queue to complete.
*/
SOKOL_GFX_API_DECL void sgext_wait_for_gpu(void);

/*
    sgext_frame_index

    The frame sg_commit() will close; it advances on every commit.
    (sg_query_stats().cur_frame.frame_index reads 0 between commits, so it can't key per-frame limits)
*/
SOKOL_GFX_API_DECL uint32_t sgext_frame_index(void);

/*
    sgext_fence

    Marks the GPU work encoded so far. sgext_wait_fence blocks until complete, committing first
    if still in the current frame; sgext_fence_signaled polls, and needs the frame committed.
*/
typedef struct sgext_fence { void* ptr; } sgext_fence;
SOKOL_GFX_API_DECL sgext_fence sgext_make_fence(void);
SOKOL_GFX_API_DECL void sgext_wait_fence(sgext_fence fence);
SOKOL_GFX_API_DECL bool sgext_fence_signaled(sgext_fence fence);
SOKOL_GFX_API_DECL void sgext_destroy_fence(sgext_fence fence);

#ifdef __cplusplus
} // extern "C"
#endif

#endif // SOKOL_GFX_EXT_SYNC_INCLUDED

// ██ ███    ███ ██████  ██      ███████ ███    ███ ███████ ███    ██ ████████  █████  ████████ ██  ██████  ███    ██
// ██ ████  ████ ██   ██ ██      ██      ████  ████ ██      ████   ██    ██    ██   ██    ██    ██ ██    ██ ████   ██
// ██ ██ ████ ██ ██████  ██      █████   ██ ████ ██ █████   ██ ██  ██    ██    ███████    ██    ██ ██    ██ ██ ██  ██
// ██ ██  ██  ██ ██      ██      ██      ██  ██  ██ ██      ██  ██ ██    ██    ██   ██    ██    ██ ██    ██ ██  ██ ██
// ██ ██      ██ ██      ███████ ███████ ██      ██ ███████ ██   ████    ██    ██   ██    ██    ██  ██████  ██   ████
//
// >>implementation
#ifdef SOKOL_GFX_EXT_SYNC_IMPL
#define SOKOL_GFX_EXT_SYNC_IMPL_INCLUDED (1)

#ifndef SOKOL_GFX_IMPL_INCLUDED
#error "Please include sokol_gfx implementation before sokol_gfx_ext_sync.h implementation"
#endif

#if defined(_SOKOL_ANY_GL)

void _sgext_gl_commit_and_wait(void)
{
    sg_commit();
    glFinish();
}

void _sgext_gl_wait_for_gpu(void)
{
    glFinish();
}

sgext_fence _sgext_gl_make_fence(void)
{
    sgext_fence f = { (void*)glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0) };
    return f;
}

void _sgext_gl_wait_fence(sgext_fence fence)
{
    glClientWaitSync((GLsync)fence.ptr, GL_SYNC_FLUSH_COMMANDS_BIT, UINT64_MAX);
}

bool _sgext_gl_fence_signaled(sgext_fence fence)
{
    GLenum res = glClientWaitSync((GLsync)fence.ptr, GL_SYNC_FLUSH_COMMANDS_BIT, 0);
    return res == GL_ALREADY_SIGNALED || res == GL_CONDITION_SATISFIED;
}

void _sgext_gl_destroy_fence(sgext_fence fence)
{
    glDeleteSync((GLsync)fence.ptr);
}

#elif defined(SOKOL_METAL)

void _sgext_mtl_commit_and_wait(void)
{
    // Grab command buffer reference before commit (ARC will retain it)
    id<MTLCommandBuffer> cmd_buffer = _sg.mtl.cmd_buffer;

    sg_commit();

    // Wait for GPU to complete (sokol nils it, but our reference is still valid)
    if (cmd_buffer)
        [cmd_buffer waitUntilCompleted];
}

void _sgext_mtl_wait_for_gpu(void)
{
    // Ensure all prior GPU work on the command queue completes
    if (_sg.mtl.cmd_buffer) {
        _sgext_mtl_commit_and_wait();
        return;
    }
    id<MTLCommandQueue> cmd_queue = _sg.mtl.cmd_queue;
    id<MTLCommandBuffer> sync_buffer = [cmd_queue commandBuffer];
    [sync_buffer commit];
    [sync_buffer waitUntilCompleted];
}

sgext_fence _sgext_mtl_make_fence(void)
{
    sgext_fence f = { _sg.mtl.cmd_buffer ? (void*)CFRetain((__bridge CFTypeRef)_sg.mtl.cmd_buffer) : NULL };
    return f;
}

void _sgext_mtl_wait_fence(sgext_fence fence)
{
    id<MTLCommandBuffer> cmd_buffer = (__bridge id<MTLCommandBuffer>)fence.ptr;
    if (cmd_buffer.status < MTLCommandBufferStatusCommitted) {
        _sgext_mtl_commit_and_wait();
        return;
    }
    [cmd_buffer waitUntilCompleted];
}

bool _sgext_mtl_fence_signaled(sgext_fence fence)
{
    id<MTLCommandBuffer> cmd_buffer = (__bridge id<MTLCommandBuffer>)fence.ptr;
    return cmd_buffer.status >= MTLCommandBufferStatusCompleted;
}

void _sgext_mtl_destroy_fence(sgext_fence fence)
{
    CFRelease((CFTypeRef)fence.ptr);
}

#elif defined(SOKOL_VULKAN)

void _sgext_vk_commit_and_wait(void)
{
    sg_commit();
    vkDeviceWaitIdle((VkDevice)_sg.vk.dev);
}

void _sgext_vk_wait_for_gpu(void)
{
    vkDeviceWaitIdle((VkDevice)_sg.vk.dev);
}

// Device-wide: waiting on a fence waits for all submitted work. Holds the frame index + 1.
sgext_fence _sgext_vk_make_fence(void)
{
    sgext_fence f = { (void*)((uintptr_t)_sg.frame_index + 1) };
    return f;
}

// Every slot fence but the open frame's signaled means all submitted work is done.
bool _sgext_vk_fence_signaled(sgext_fence fence)
{
    if ((uintptr_t)fence.ptr - 1 == (uintptr_t)_sg.frame_index)
        return false;
    VkDevice dev = (VkDevice)_sg.vk.dev;
    for (int slot = 0; slot < SG_NUM_INFLIGHT_FRAMES; ++slot) {
        if (_sg.vk.frame.cmd_buf && slot == (int)_sg.vk.frame_slot)
            continue;
        if (vkGetFenceStatus(dev, _sg.vk.frame.slot[slot].fence) != VK_SUCCESS)
            return false;
    }
    return true;
}

void _sgext_vk_wait_fence(sgext_fence fence)
{
    (void)fence;
    sg_commit();
    vkDeviceWaitIdle((VkDevice)_sg.vk.dev);
}

void _sgext_vk_destroy_fence(sgext_fence fence)
{
    (void)fence;
}

#endif

// ██████  ██    ██ ██████  ██      ██  ██████
// ██   ██ ██    ██ ██   ██ ██      ██ ██
// ██████  ██    ██ ██████  ██      ██ ██
// ██      ██    ██ ██   ██ ██      ██ ██
// ██       ██████  ██████  ███████ ██  ██████
//
// >>public
void sgext_commit_and_wait(void) {
#if defined(_SOKOL_ANY_GL)
    _sgext_gl_commit_and_wait();
#elif defined(SOKOL_METAL)
    _sgext_mtl_commit_and_wait();
#elif defined(SOKOL_VULKAN)
    _sgext_vk_commit_and_wait();
#else
#error "INVALID BACKEND"
#endif
}

void sgext_wait_for_gpu(void)
{
#if defined(_SOKOL_ANY_GL)
    _sgext_gl_wait_for_gpu();
#elif defined(SOKOL_METAL)
    _sgext_mtl_wait_for_gpu();
#elif defined(SOKOL_VULKAN)
    _sgext_vk_wait_for_gpu();
#else
#error "INVALID BACKEND"
#endif
}

uint32_t sgext_frame_index(void)
{
    return _sg.frame_index;
}

sgext_fence sgext_make_fence(void)
{
#if defined(_SOKOL_ANY_GL)
    return _sgext_gl_make_fence();
#elif defined(SOKOL_METAL)
    return _sgext_mtl_make_fence();
#elif defined(SOKOL_VULKAN)
    return _sgext_vk_make_fence();
#else
#error "INVALID BACKEND"
#endif
}

void sgext_wait_fence(sgext_fence fence)
{
    if (!fence.ptr) return;
#if defined(_SOKOL_ANY_GL)
    _sgext_gl_wait_fence(fence);
#elif defined(SOKOL_METAL)
    _sgext_mtl_wait_fence(fence);
#elif defined(SOKOL_VULKAN)
    _sgext_vk_wait_fence(fence);
#else
#error "INVALID BACKEND"
#endif
}

bool sgext_fence_signaled(sgext_fence fence)
{
    if (!fence.ptr) return true;
#if defined(_SOKOL_ANY_GL)
    return _sgext_gl_fence_signaled(fence);
#elif defined(SOKOL_METAL)
    return _sgext_mtl_fence_signaled(fence);
#elif defined(SOKOL_VULKAN)
    return _sgext_vk_fence_signaled(fence);
#else
#error "INVALID BACKEND"
#endif
}

void sgext_destroy_fence(sgext_fence fence)
{
    if (!fence.ptr) return;
#if defined(_SOKOL_ANY_GL)
    _sgext_gl_destroy_fence(fence);
#elif defined(SOKOL_METAL)
    _sgext_mtl_destroy_fence(fence);
#elif defined(SOKOL_VULKAN)
    _sgext_vk_destroy_fence(fence);
#else
#error "INVALID BACKEND"
#endif
}

#endif // SOKOL_GFX_EXT_SYNC_IMPL
