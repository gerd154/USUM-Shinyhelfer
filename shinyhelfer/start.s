.syntax unified
.arm
.section .crt0,"ax"
.global _start
_start:
    b init_plugin
    .global __service_ptr
__service_ptr:
    .word 0
init_plugin:
    push {r4, lr}
    ldr r0, =__bss_start__
    ldr r1, =__bss_end__
    mov r2, #0
1:  cmp r0, r1
    strlo r2, [r0], #4
    blo 1b
    bl plugin_init
    pop {r4, pc}
.ltorg

.text
.global present_hook
present_hook:
    push {r0-r3, r12, lr}
    mov r1, r2
    mov r2, r3
    ldr r3, [sp, #24]
    ldr r12, [sp, #28]
    sub sp, sp, #8
    str r12, [sp]
    bl draw_menu
    add sp, sp, #8
    pop {r0-r3, r12, lr}
    push {r4-r12, lr}
    mov r6, r0
    ldr pc, =0x279A9C

.global map_hook
map_hook:
    movne r2, #1
    moveq r2, #3
    mov r3, #0x10000000
    push {r1, r3}
    svc #0x1f
    pop {r1, r3}
    cmp r0, #0
    bmi 2f
    cmp r5, #0
    addne r1, r1, #40
    ldrne r3, =pad_state
    strne r1, [r3]
2:  ldr pc, =0x172238

.global code_physical_address
code_physical_address:
    mov r1, #0
    svc #0x90
    bx lr
.global invalidate_instruction_cache
invalidate_instruction_cache:
    svc #0x94
    bx lr
.ltorg


.global original_start_sound
original_start_sound:
    push {r3, r4, r5, lr}
    mov r4, r1
    ldr pc, =0x002ae310

.ltorg


.macro resume_game target
    // Restore r12 and SP along with the game continuation address.
    push {r12, lr}
    ldr r12, =\target
    ldr r12, [r12]
    str r12, [sp, #4]
    pop {r12, pc}
.endm

.global original_write_player_volume
original_write_player_volume:
    push {r4, lr}
    mov r4, r0
    resume_game resume_write_volume
.ltorg

.global observe_wild_party
observe_wild_party:
    push {r0-r3, r12, lr}
    ldr r0, [r4, #0x590]
    bl count_wild_party
    pop {r0-r3, r12, lr}
    ldr r0, [r4, #0x590]
    ldrb r0, [r0, #0x18]
    ldr pc, =0x003988b8
.ltorg


.global game_input_hook
game_input_hook:
    push {r0-r3, r12, lr}
    mov r0, r4
    bl filter_game_input
    pop {r0-r3, r12, lr}
    mov r0, r4
    ldr r12, =0x0034e330
    blx r12
    ldr pc, =0x0034eef0
.ltorg

.global original_sos_lottery
original_sos_lottery:
    push {r0-r11, lr}
    sub sp, sp, #124
    resume_game resume_sos_lottery

.ltorg

.global original_gift_place
original_gift_place:
    push {r0-r11, lr}
    sub sp, sp, #12
    resume_game resume_gift_place
.ltorg

// ITEM_GetBallID is a leaf. Preserve the client constructor's r5 success flag.
.global capture_animation_hook
capture_animation_hook:
    push {r4, lr}
    ldr r3, =0x005bb6da
    mov r1, #0
    ldr r12, =0x00375d20
    blx r12
    mov r4, r0
    ldr r1, [sp, #4]
    mov r2, r5
    ldr r3, [sp, #12]
    bl observe_capture_animation
    mov r0, r4
    pop {r4, pc}
.ltorg

.global finish_wild_battle_hook
finish_wild_battle_hook:
    push {r0-r3, r12, lr}
    bl finish_battle_observation
    pop {r0-r3, r12, lr}
    push {r4-r8, lr}
    mov r5, r0
    ldr pc, =0x00398cb8
.ltorg

.global move_category_hook
move_category_hook:
    push {r0-r3, r12, lr}
    mov r1, lr
    mov r2, r4
    mov r3, r6
    bl observe_move_category
    pop {r0-r3, r12, lr}
    mov r1, #1
    push {r4, lr}
    ldr pc, =0x00326344
.ltorg

.global pp_consume_hook
pp_consume_hook:
    push {r4, lr}
    mov r4, r0
    bl original_pp_consume
    push {r0, r1}
    mov r0, r4
    bl observe_pp_actor
    pop {r0, r1}
    pop {r4, pc}
original_pp_consume:
    rsb r3, r1, r1, lsl #3
    add r3, r0, r3, lsl #1
    push {r12, lr}
    ldr r12, =resume_pp_consume
    ldr r12, [r12]
    str r12, [sp, #4]
    pop {r12, pc}
.ltorg

.global active_pp_consume_hook
active_pp_consume_hook:
    push {r4, lr}
    mov r4, r0
    bl original_active_pp_consume
    push {r0, r1}
    mov r0, r4
    bl observe_pp_actor
    pop {r0, r1}
    pop {r4, pc}
original_active_pp_consume:
    push {r4, r5, r6, lr}
    mov r4, r0
    ldr r12, =resume_active_pp_consume
    ldr pc, [r12]
.ltorg

.global flush_code_range
flush_code_range:
    svc #0x91
    bx lr

.global duplicate_service_session
duplicate_service_session:
    svc #0xb0
    bx lr
