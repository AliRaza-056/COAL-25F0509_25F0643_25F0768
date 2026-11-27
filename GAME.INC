STATE_TITLE          equ 0
STATE_PLAYING        equ 1
STATE_PAUSED         equ 2
STATE_DYING           equ 3
STATE_LIFE_LOST       equ 4
STATE_WIN_SEQUENCE    equ 5
STATE_LEVEL_COMPLETE  equ 6
STATE_GAME_OVER       equ 7
STATE_EXIT            equ 8

ENEMY_COUNT equ 6
ENEMY_SIZE  equ 10
E_TYPE      equ 0
E_STATE     equ 1
E_X         equ 2
E_Y         equ 4
E_DIR       equ 6
E_TIMER     equ 7
E_ACTIVE    equ 8
E_PHASE     equ 9
E_GOOMBA    equ 1
E_KOOPA     equ 2
E_WALK      equ 1
E_FLAT      equ 2
E_SHELL     equ 3
E_SLIDE     equ 4

GameStep:
    xor  ax, ax
    mov  al, [game_state]
    cmp  al, STATE_EXIT
    ja   .invalid
    shl  ax, 1
    mov  bx, ax
    jmp  word [GameStateTable+bx]
.invalid:
    ret

TitleStep:
    cmp  byte [key_states+48h], 0
    je   .check_down
    cmp  byte [menu_latch], 0
    jne  .check_enter
    xor  byte [menu_choice], 1
    mov  byte [menu_latch], 1
    jmp  .check_enter
.check_down:
    cmp  byte [key_states+50h], 0
    je   .clear_menu_latch
    cmp  byte [menu_latch], 0
    jne  .check_enter
    xor  byte [menu_choice], 1
    mov  byte [menu_latch], 1
    jmp  .check_enter
.clear_menu_latch:
    mov  byte [menu_latch], 0
.check_enter:
    cmp  byte [key_states+1Ch], 0
    je   .check_escape
    cmp  byte [enter_latch], 0
    jne  .draw
    mov  byte [enter_latch], 1
    cmp  byte [menu_choice], 0
    jne  .exit
    call NewGame
    mov  byte [game_state], STATE_PLAYING
    jmp  .draw
.check_escape:
    mov  byte [enter_latch], 0
    cmp  byte [key_states+01h], 0
    je   .clear_escape
    cmp  byte [escape_latch], 0
    jne  .draw
    mov  byte [game_state], STATE_EXIT
    jmp  .draw
.clear_escape:
    mov  byte [escape_latch], 0
    jmp  .draw
.exit:
    mov  byte [game_state], STATE_EXIT
.draw:
    mov  ah, STATE_TITLE         ; redraw only when the picture would change
    mov  al, [menu_choice]
    cmp  ax, [screen_key]
    je   .done
    mov  [screen_key], ax
    call DrawTitleScreen
.done:
    ret

PlayingStep:
    cmp  byte [key_states+19h], 0
    je   .pause_released
    cmp  byte [pause_latch], 0
    jne  .check_escape
    mov  byte [pause_latch], 1
    mov  byte [game_state], STATE_PAUSED
    call RenderFrame
    call DrawHUD
    mov  byte [screen_row], 11
    mov  byte [screen_col], 7
    mov  byte [screen_color], 14
    mov  si, paused_text
    call ScreenPrint
    ret
.pause_released:
    mov  byte [pause_latch], 0
.check_escape:
    cmp  byte [key_states+01h], 0
    je   .update
    mov  byte [game_state], STATE_TITLE
    mov  byte [menu_choice], 0
    mov  byte [escape_latch], 1
    ret
.update:
    xor  ax, ax
    mov  al, [movement_y_fp+1]   ; (a WORD read here would also pick up vx!)
    add  ax, [movement_height]
    mov  [previous_feet_y], ax
    call UpdateMovement
    cmp  byte [game_state], STATE_DYING
    je   .draw_dying
    call UpdateEnemies
    call UpdateMushroom
    call ResolveEntityContacts
    call CollectMapCoins
    cmp  byte [game_state], STATE_DYING
    je   .draw_dying
    cmp  word [remaining_seconds], 0
    jne  .check_flag
    call BeginDeath
    jmp  .draw_dying
.check_flag:
    call CheckFlagContact
    cmp  byte [invuln_ticks], 0
    je   .draw
    dec  byte [invuln_ticks]
.draw:
    call RenderFrame
    call DrawHUD
    ret
.draw_dying:
    call DrawDeathScene
    ret

PausedStep:
    cmp  byte [key_states+19h], 0
    je   .pause_release
    cmp  byte [pause_latch], 0
    jne  .show
    mov  byte [pause_latch], 1
    mov  byte [game_state], STATE_PLAYING
    ret
.pause_release:
    mov  byte [pause_latch], 0
.show:
    ret

DyingStep:
    inc  byte [death_frames]
    cmp  byte [death_frames], 8
    ja   .fall
    sub  word [movement_y_fp], 512
    jmp  .draw
.fall:
    cmp  byte [movement_y_fp+1], 208 ; already below the screen: stop (avoids 8-bit wrap)
    jae  .draw
    add  word [movement_y_fp], 1024
.draw:
    call DrawDeathScene
    cmp  byte [death_frames], 27
    jb   .done
    cmp  byte [lives], 0
    je   .game_over
    dec  byte [lives]
    cmp  byte [lives], 0
    je   .game_over
    mov  byte [life_lost_frames], 0
    mov  byte [game_state], STATE_LIFE_LOST
.done:
    ret
.game_over:
    mov  byte [game_state], STATE_GAME_OVER
    ret

LifeLostStep:
    mov  ah, STATE_LIFE_LOST     ; draw the picture once, then just count frames
    xor  al, al
    cmp  ax, [screen_key]
    je   .count
    mov  [screen_key], ax
    call DrawLifeLostScreen
.count:
    inc  byte [life_lost_frames]
    cmp  byte [life_lost_frames], 36
    jb   .done
    call ResetLevel
    mov  byte [game_state], STATE_PLAYING
.done:
    ret

WinSequenceStep:
    inc  byte [win_frames]
    mov  ax, [movement_x_int]
    cmp  ax, [win_target_x]
    je   .at_flag
    ja   .slide_left
    inc  word [movement_x_int]
    mov  byte [movement_facing_left], 0
    mov  word [movement_vx], 0100h
    jmp  .render
.slide_left:
    dec  word [movement_x_int]
    mov  byte [movement_facing_left], 1
    mov  word [movement_vx], 0FF00h
    jmp  .render
.at_flag:
    mov  word [movement_vx], 0
.render:
    call UpdateCamera
    call RenderFrame
    call DrawHUD
    cmp  byte [win_frames], 36
    jb   .done
    mov  ax, [remaining_seconds]
    mov  bx, 50
    mul  bx
    mov  [win_bonus], ax         ; remember bonus and the score BEFORE it,
    mov  bx, [score_low]         ; so the Level Complete screen can show both
    mov  [win_score_low], bx
    mov  bx, [score_high]
    mov  [win_score_high], bx
    push ax
    call AddScore
    add  sp, 2
    mov  byte [game_state], STATE_LEVEL_COMPLETE
.done:
    ret

LevelCompleteStep:
    mov  ah, STATE_LEVEL_COMPLETE
    xor  al, al
    cmp  ax, [screen_key]
    je   .input
    mov  [screen_key], ax
    call DrawLevelCompleteScreen
.input:
    cmp  byte [key_states+1Ch], 0
    jne  .press
    mov  byte [enter_latch], 0
    ret
.press:
    cmp  byte [enter_latch], 0
    jne  .done
    mov  byte [enter_latch], 1
    call NewGame
.done:
    ret

GameOverStep:
    mov  ah, STATE_GAME_OVER
    xor  al, al
    cmp  ax, [screen_key]
    je   .input
    mov  [screen_key], ax
    call DrawGameOverScreen
.input:
    cmp  byte [key_states+1Ch], 0
    jne  .press
    mov  byte [enter_latch], 0
    ret
.press:
    cmp  byte [enter_latch], 0
    jne  .done
    mov  byte [enter_latch], 1
    call NewGame
.done:
    ret

ResetLevel:
    call ResetMap
    call ResetMovement
    call ResetEnemies
    mov  byte [mushroom_active], 0
    mov  byte [hero_form], 0
    mov  word [movement_height], 16
    mov  byte [invuln_ticks], 0
    mov  byte [stomp_chain], 0
    call ResetGameTimer
    ret

NewGame:
    mov  word [score_low], 0
    mov  word [score_high], 0
    mov  byte [coin_count], 0
    mov  byte [lives], 3
    mov  byte [hero_form], 0
    mov  word [movement_height], 16
    mov  byte [menu_choice], 0
    mov  byte [menu_latch], 0
    mov  byte [pause_latch], 0
    mov  byte [escape_latch], 0
    mov  byte [game_state], STATE_TITLE
    call ResetLevel
    ret

ResetEnemies:
    mov  byte [enemy_table+0*ENEMY_SIZE+E_TYPE], E_GOOMBA
    mov  byte [enemy_table+0*ENEMY_SIZE+E_STATE], E_WALK
    mov  word [enemy_table+0*ENEMY_SIZE+E_X], 160
    mov  word [enemy_table+0*ENEMY_SIZE+E_Y], 144
    mov  byte [enemy_table+0*ENEMY_SIZE+E_DIR], 1
    mov  byte [enemy_table+0*ENEMY_SIZE+E_TIMER], 0
    mov  byte [enemy_table+0*ENEMY_SIZE+E_ACTIVE], 1
    mov  byte [enemy_table+0*ENEMY_SIZE+E_PHASE], 0

    mov  byte [enemy_table+1*ENEMY_SIZE+E_TYPE], E_GOOMBA
    mov  byte [enemy_table+1*ENEMY_SIZE+E_STATE], E_WALK
    mov  word [enemy_table+1*ENEMY_SIZE+E_X], 280
    mov  word [enemy_table+1*ENEMY_SIZE+E_Y], 144
    mov  byte [enemy_table+1*ENEMY_SIZE+E_DIR], 0
    mov  byte [enemy_table+1*ENEMY_SIZE+E_TIMER], 0
    mov  byte [enemy_table+1*ENEMY_SIZE+E_ACTIVE], 1
    mov  byte [enemy_table+1*ENEMY_SIZE+E_PHASE], 0

    mov  byte [enemy_table+2*ENEMY_SIZE+E_TYPE], E_KOOPA
    mov  byte [enemy_table+2*ENEMY_SIZE+E_STATE], E_WALK
    mov  word [enemy_table+2*ENEMY_SIZE+E_X], 360
    mov  word [enemy_table+2*ENEMY_SIZE+E_Y], 144
    mov  byte [enemy_table+2*ENEMY_SIZE+E_DIR], 0
    mov  byte [enemy_table+2*ENEMY_SIZE+E_TIMER], 0
    mov  byte [enemy_table+2*ENEMY_SIZE+E_ACTIVE], 1
    mov  byte [enemy_table+2*ENEMY_SIZE+E_PHASE], 0

    mov  byte [enemy_table+3*ENEMY_SIZE+E_TYPE], E_GOOMBA
    mov  byte [enemy_table+3*ENEMY_SIZE+E_STATE], E_WALK
    mov  word [enemy_table+3*ENEMY_SIZE+E_X], 520
    mov  word [enemy_table+3*ENEMY_SIZE+E_Y], 144
    mov  byte [enemy_table+3*ENEMY_SIZE+E_DIR], 1
    mov  byte [enemy_table+3*ENEMY_SIZE+E_TIMER], 0
    mov  byte [enemy_table+3*ENEMY_SIZE+E_ACTIVE], 1
    mov  byte [enemy_table+3*ENEMY_SIZE+E_PHASE], 0

    mov  byte [enemy_table+4*ENEMY_SIZE+E_TYPE], E_KOOPA
    mov  byte [enemy_table+4*ENEMY_SIZE+E_STATE], E_WALK
    mov  word [enemy_table+4*ENEMY_SIZE+E_X], 680
    mov  word [enemy_table+4*ENEMY_SIZE+E_Y], 144
    mov  byte [enemy_table+4*ENEMY_SIZE+E_DIR], 0
    mov  byte [enemy_table+4*ENEMY_SIZE+E_TIMER], 0
    mov  byte [enemy_table+4*ENEMY_SIZE+E_ACTIVE], 1
    mov  byte [enemy_table+4*ENEMY_SIZE+E_PHASE], 0

    mov  byte [enemy_table+5*ENEMY_SIZE+E_TYPE], E_GOOMBA
    mov  byte [enemy_table+5*ENEMY_SIZE+E_STATE], E_WALK
    mov  word [enemy_table+5*ENEMY_SIZE+E_X], 840
    mov  word [enemy_table+5*ENEMY_SIZE+E_Y], 144
    mov  byte [enemy_table+5*ENEMY_SIZE+E_DIR], 0
    mov  byte [enemy_table+5*ENEMY_SIZE+E_TIMER], 0
    mov  byte [enemy_table+5*ENEMY_SIZE+E_ACTIVE], 1
    mov  byte [enemy_table+5*ENEMY_SIZE+E_PHASE], 0
    ret

BeginDeath:
    cmp  byte [game_state], STATE_DYING
    je   .done
    mov  byte [game_state], STATE_DYING
    mov  byte [death_frames], 0
    mov  word [movement_vx], 0
    mov  word [movement_vy], 0
    mov  byte [movement_grounded], 0
.done:
    ret

UpdateEnemies:
    push ax
    push bx
    push cx
    push dx
    push si

    mov  si, enemy_table
    mov  cx, ENEMY_COUNT
.loop:
    cmp  byte [si+E_ACTIVE], 0
    jne  .active_entity
    jmp  near .next
.active_entity:
    cmp  byte [si+E_STATE], E_FLAT
    jne  .not_flat
    dec  byte [si+E_TIMER]
    jz   .flat_expired
    jmp  near .next
.flat_expired:
    mov  byte [si+E_ACTIVE], 0
    jmp  .next
.not_flat:
    cmp  byte [si+E_STATE], E_SHELL
    jne  .not_stationary_shell
    jmp  near .next
.not_stationary_shell:
    mov  ax, [si+E_X]
    cmp  ax, [camera_x]
    jae  .not_behind
    mov  bx, [camera_x]
    sub  bx, ax
    cmp  bx, 32
    jbe  .not_behind
    jmp  near .remove
.not_behind:
    mov  ax, [si+E_X]
    sub  ax, [camera_x]
    cmp  ax, 336
    jbe  .within_view
    jmp  near .next
.within_view:
    cmp  byte [si+E_STATE], E_SLIDE
    jne  .walk
    cmp  byte [si+E_DIR], 0
    jne  .slide_right
    sub  word [si+E_X], 5
    jmp  .slide_wall
.slide_right:
    add  word [si+E_X], 5
.slide_wall:
    cmp  byte [si+E_TIMER], 0
    je   .slide_move_check
    dec  byte [si+E_TIMER]
.slide_move_check:
    mov  ax, [si+E_X]
    add  ax, 8
    xor  dx, dx
    mov  dl, [si+E_Y]
    add  dx, 8
    push dx
    push ax
    call IsSolidAt
    add  sp, 4
    test ax, ax
    jnz  .shell_blocked
    jmp  near .next
.shell_blocked:
    xor  byte [si+E_DIR], 1
    jmp  near .next
.walk:
    inc  byte [si+E_PHASE]
    test byte [si+E_PHASE], 1
    jz   .walk_step
    jmp  near .next
.walk_step:
    cmp  byte [si+E_DIR], 0
    jne  .walk_right
    sub  word [si+E_X], 1
    jmp  near .walk_check
.walk_right:
    add  word [si+E_X], 1
.walk_check:
    mov  ax, [si+E_X]
    cmp  byte [si+E_DIR], 0
    je   .wall_left
    add  ax, 15
    jmp  .check_wall
.wall_left:
    dec  ax
.check_wall:
    xor  dx, dx
    mov  dl, [si+E_Y]
    add  dx, 8
    push dx
    push ax
    call IsSolidAt
    add  sp, 4
    test ax, ax
    jnz  .turn
    cmp  byte [si+E_TYPE], E_KOOPA
    jne  .goomba_floor
    mov  ax, [si+E_X]
    cmp  byte [si+E_DIR], 0
    je   .ledge_left
    add  ax, 15
    jmp  .ledge_check
.ledge_left:
    dec  ax
.ledge_check:
    xor  dx, dx
    mov  dl, [si+E_Y]
    add  dx, 17
    push dx
    push ax
    call GetTile
    add  sp, 4
    test ax, ax
    jnz  .next
.turn:
    xor  byte [si+E_DIR], 1
    jmp  .next
.goomba_floor:
    mov  ax, [si+E_X]
    add  ax, 8
    xor  dx, dx
    mov  dl, [si+E_Y]
    add  dx, 17
    push dx
    push ax
    call GetTile
    add  sp, 4
    test ax, ax
    jnz  .next
    add  byte [si+E_Y], 2
    cmp  byte [si+E_Y], 192
    jae  .remove
    jmp  .next
.remove:
    mov  byte [si+E_ACTIVE], 0
.next:
    add  si, ENEMY_SIZE
    dec  cx
    jz   .enemy_updates_done
    jmp  .loop

.enemy_updates_done:
    mov  si, enemy_table
    mov  cx, ENEMY_COUNT
.shell_loop:
    cmp  byte [si+E_ACTIVE], 0
    je   .shell_next
    cmp  byte [si+E_STATE], E_SLIDE
    jne  .shell_next
    push si
    mov  di, enemy_table
    mov  bx, ENEMY_COUNT
.hit_loop:
    cmp  byte [di+E_ACTIVE], 0
    je   .hit_next
    cmp  si, di
    je   .hit_next
    cmp  byte [di+E_STATE], E_FLAT
    je   .hit_next
    mov  ax, [si+E_X]
    add  ax, 16
    cmp  ax, [di+E_X]
    jbe  .hit_next
    mov  ax, [di+E_X]
    add  ax, 16
    cmp  ax, [si+E_X]
    jbe  .hit_next
    mov  ax, [si+E_Y]
    add  ax, 16
    cmp  ax, [di+E_Y]
    jbe  .hit_next
    mov  ax, [di+E_Y]
    add  ax, 16
    cmp  ax, [si+E_Y]
    jbe  .hit_next
    mov  byte [di+E_ACTIVE], 0
    mov  ax, 500
    push ax
    call AddScore
    add  sp, 2
.hit_next:
    add  di, ENEMY_SIZE
    dec  bx
    jnz  .hit_loop
    pop  si
.shell_next:
    add  si, ENEMY_SIZE
    loop .shell_loop

    pop  si
    pop  dx
    pop  cx
    pop  bx
    pop  ax
    ret

; ----------------------------------------------------------------------------
; UpdateMushroom
; Purpose : moves the mushroom one frame. On the ground it walks sideways
;           (turning at walls). When it has no floor under it, it drops
;           STRAIGHT DOWN with a little acceleration (no sideways drift), lands
;           exactly on top of the floor tile, then keeps walking.
; Inputs  : mushroom_* variables      Outputs: mushroom_* variables
; Changes : no registers
; ----------------------------------------------------------------------------
UpdateMushroom:
    push ax
    push dx
    cmp  byte [mushroom_active], 0
    jne  .active
    jmp  .done
.active:
    call MushroomOnGround
    test ax, ax
    jnz  .walk

.fall:                           ; ---- falling: vertical movement only ----
    mov  ax, [mushroom_fall]
    cmp  ax, 4
    jae  .fall_speed_ready
    inc  ax
    mov  [mushroom_fall], ax
.fall_speed_ready:
    add  [mushroom_y], ax
    call MushroomOnGround
    test ax, ax
    jz   .check_pit
    mov  ax, [mushroom_y]        ; landed: snap onto the top of the tile
    add  ax, 16
    and  ax, 0FFF0h
    sub  ax, 16
    mov  [mushroom_y], ax
    mov  word [mushroom_fall], 0
    jmp  .done
.check_pit:
    cmp  word [mushroom_y], 192
    jb   .done
    mov  byte [mushroom_active], 0
    jmp  .done

.walk:                           ; ---- on the ground: walk left/right ----
    mov  word [mushroom_fall], 0
    cmp  byte [mushroom_dir], 0
    jne  .right
    mov  ax, [mushroom_x]
    dec  ax
    jmp  .wall_probe
.right:
    mov  ax, [mushroom_x]
    add  ax, 16
.wall_probe:
    mov  dx, [mushroom_y]
    add  dx, 8
    push dx
    push ax
    call IsSolidAt
    add  sp, 4
    test ax, ax
    jz   .move
    xor  byte [mushroom_dir], 1  ; wall in front: turn around
    jmp  .left_behind
.move:
    cmp  byte [mushroom_dir], 0
    jne  .move_right
    dec  word [mushroom_x]
    jmp  .left_behind
.move_right:
    inc  word [mushroom_x]
.left_behind:
    mov  ax, [mushroom_x]        ; far to the left of the camera: remove it
    add  ax, 32
    cmp  ax, [camera_x]
    jae  .done
    mov  byte [mushroom_active], 0
.done:
    pop  dx
    pop  ax
    ret

; ----------------------------------------------------------------------------
; MushroomOnGround
; Purpose : tests whether a solid tile lies directly under either foot of the
;           mushroom (left foot x+2, right foot x+13, row y+16).
; Inputs  : mushroom_x, mushroom_y      Outputs: AX = 1 if supported, else 0
; Changes : AX
; ----------------------------------------------------------------------------
MushroomOnGround:
    push dx
    mov  dx, [mushroom_y]
    add  dx, 16
    mov  ax, [mushroom_x]
    add  ax, 2
    push dx
    push ax
    call IsSolidAt
    add  sp, 4
    test ax, ax
    jnz  .done
    mov  dx, [mushroom_y]
    add  dx, 16
    mov  ax, [mushroom_x]
    add  ax, 13
    push dx
    push ax
    call IsSolidAt
    add  sp, 4
.done:
    pop  dx
    ret

ResolveEntityContacts:
    push ax
    push bx
    push cx
    push dx
    push si

    mov  si, enemy_table
    mov  cx, ENEMY_COUNT
.enemy_loop:
    cmp  byte [si+E_ACTIVE], 0
    jne  .active_contact
    jmp  near .next
.active_contact:
    mov  ax, [movement_x_int]
    push ax
    xor  ax, ax
    mov  al, [movement_y_fp+1]
    push ax
    mov  ax, 16
    push ax
    mov  ax, [movement_height]
    push ax
    mov  ax, [si+E_X]
    push ax
    xor  ax, ax
    mov  al, [si+E_Y]
    push ax
    mov  ax, 16
    push ax
    push ax
    call RectOverlap
    add  sp, 16
    test ax, ax
    jnz  .overlapping
    jmp  near .next
.overlapping:
    cmp  byte [si+E_STATE], E_FLAT
    jne  .not_flat_contact
    jmp  near .next
.not_flat_contact:
    cmp  byte [si+E_STATE], E_SHELL
    je   .kick_shell
    cmp  byte [si+E_STATE], E_SLIDE
    jne  .check_stomp
    cmp  byte [si+E_TIMER], 0
    je   .check_stomp
    jmp  near .next
.check_stomp:
    cmp  word [movement_vy], 0
    jle  .hurt_or_shell
    mov  ax, [previous_feet_y]
    mov  bx, [si+E_Y]
    add  bx, 8
    cmp  ax, bx
    jae  .hurt_or_shell
    cmp  byte [si+E_STATE], E_SLIDE
    je   .stop_shell
    cmp  byte [si+E_TYPE], E_KOOPA
    je   .make_shell
    mov  byte [si+E_STATE], E_FLAT
    mov  byte [si+E_TIMER], 18
    jmp  .stomp_score
.make_shell:
    mov  byte [si+E_STATE], E_SHELL
.stomp_score:
    call AwardStomp
    mov  word [movement_vy], 0FB00h
    mov  byte [movement_grounded], 0
    jmp  .next
.stop_shell:
    mov  byte [si+E_STATE], E_SHELL
    mov  byte [si+E_TIMER], 0
    call AwardStomp
    mov  word [movement_vy], 0FB00h
    mov  byte [movement_grounded], 0
    jmp  .next
.kick_shell:
    mov  byte [si+E_STATE], E_SLIDE
    mov  byte [si+E_TIMER], 8
    mov  ax, 400
    push ax
    call AddScore
    add  sp, 2
    mov  ax, [movement_x_int]
    cmp  ax, [si+E_X]
    jae  .kick_left
    mov  byte [si+E_DIR], 1
    jmp  .next
.kick_left:
    mov  byte [si+E_DIR], 0
    jmp  .next
.hurt_or_shell:
    cmp  byte [si+E_STATE], E_SLIDE
    jne  .damage
    cmp  byte [si+E_TIMER], 0
    jne  .next
.damage:
    call HurtMario
.next:
    add  si, ENEMY_SIZE
    dec  cx
    jz   .enemy_contacts_done
    jmp  .enemy_loop

.enemy_contacts_done:
    cmp  byte [mushroom_active], 0
    je   .done
    mov  ax, [movement_x_int]
    add  ax, 16
    cmp  ax, [mushroom_x]
    jbe  .done
    mov  ax, [mushroom_x]
    add  ax, 16
    cmp  ax, [movement_x_int]
    jbe  .done
    xor  ax, ax
    mov  al, [movement_y_fp+1]
    add  ax, [movement_height]
    cmp  ax, [mushroom_y]
    jbe  .done
    mov  ax, [mushroom_y]
    add  ax, 16
    xor  bx, bx
    mov  bl, [movement_y_fp+1]
    cmp  ax, bx
    jbe  .done
    mov  byte [mushroom_active], 0
    mov  ax, 1000
    push ax
    call AddScore
    add  sp, 2
    cmp  byte [hero_form], 0
    jne  .done
    mov  byte [hero_form], 1
    mov  word [movement_height], 32
    sub  word [movement_y_fp], 4096
.done:
    pop  si
    pop  dx
    pop  cx
    pop  bx
    pop  ax
    ret

RectOverlap:
    push bp
    mov  bp, sp
    push bx
    mov  ax, [bp+18]
    mov  bx, [bp+10]
    add  bx, [bp+6]
    cmp  ax, bx
    jae  .no_overlap
    mov  ax, [bp+18]
    add  ax, [bp+14]
    cmp  ax, [bp+10]
    jbe  .no_overlap
    mov  ax, [bp+16]
    mov  bx, [bp+8]
    add  bx, [bp+4]
    cmp  ax, bx
    jae  .no_overlap
    mov  ax, [bp+16]
    add  ax, [bp+12]
    cmp  ax, [bp+8]
    jbe  .no_overlap
    mov  ax, 1
    jmp  .done
.no_overlap:
    xor  ax, ax
.done:
    pop  bx
    pop  bp
    ret

HurtMario:
    cmp  byte [invuln_ticks], 0
    jne  .done
    cmp  byte [hero_form], 0
    je   .death
    mov  byte [hero_form], 0
    mov  word [movement_height], 16
    add  word [movement_y_fp], 4096
    mov  byte [invuln_ticks], 36
    ret
.death:
    call BeginDeath
.done:
    ret

AwardStomp:
    cmp  byte [stomp_chain], 10
    jae  .extra_life
    inc  byte [stomp_chain]
    xor  bx, bx
    mov  bl, [stomp_chain]
    dec  bx
    shl  bx, 1
    mov  ax, [stomp_scores+bx]
    push ax
    call AddScore
    add  sp, 2
    ret
.extra_life:
    cmp  byte [lives], 99
    jae  .done
    inc  byte [lives]
.done:
    ret

; ----------------------------------------------------------------------------
; CollectMapCoins
; Purpose : collects every coin tile that Mario's body overlaps. Mario's box is
;           shrunk by 2 pixels on each side so a coin must really be touched.
;           For each coin: tile becomes sky, +200 points, coins +1.
; Inputs  : movement_x_int, movement_y_fp (byte reads!), movement_height
; Outputs : working map, score, coin counter
; Changes : no registers
; ----------------------------------------------------------------------------
CollectMapCoins:
    push ax
    push bx
    push cx
    push dx

    xor  ax, ax
    mov  al, [movement_y_fp+1]   ; whole-pixel Mario top (BYTE read)
    mov  bx, ax
    add  ax, 2
    mov  cl, 4
    shr  ax, cl
    mov  [coin_row], ax          ; first tile row touched
    mov  ax, bx
    add  ax, [movement_height]
    sub  ax, 2
    mov  cl, 4
    shr  ax, cl
    mov  [coin_end_row], ax      ; last tile row touched
    mov  ax, [movement_x_int]
    add  ax, 2
    mov  cl, 4
    shr  ax, cl
    mov  [coin_start_col], ax    ; first tile column touched
    mov  [coin_col], ax
    mov  ax, [movement_x_int]
    add  ax, 13
    mov  cl, 4
    shr  ax, cl
    mov  [coin_end_col], ax      ; last tile column touched

.row_loop:
    mov  ax, [coin_row]
    cmp  ax, [coin_end_row]
    ja   .done
.col_loop:
    mov  ax, [coin_col]
    cmp  ax, [coin_end_col]
    ja   .next_row
    mov  cl, 4
    mov  ax, [coin_row]
    shl  ax, cl
    add  ax, 8
    push ax                      ; y (tile centre)
    mov  ax, [coin_col]
    shl  ax, cl
    add  ax, 8
    push ax                      ; x (tile centre)
    call GetTile
    add  sp, 4
    cmp  ax, TILE_COIN
    jne  .next_col
    mov  cl, 4
    mov  ax, TILE_SKY
    push ax
    mov  ax, [coin_row]
    shl  ax, cl
    add  ax, 8
    push ax
    mov  ax, [coin_col]
    shl  ax, cl
    add  ax, 8
    push ax
    call SetTileAt
    add  sp, 6
    mov  ax, 200
    push ax
    call AddScore
    add  sp, 2
    call AddCoin
.next_col:
    inc  word [coin_col]
    jmp  .col_loop
.next_row:
    mov  ax, [coin_start_col]    ; back to the FIRST column for the next row
    mov  [coin_col], ax
    inc  word [coin_row]
    jmp  .row_loop
.done:
    pop  dx
    pop  cx
    pop  bx
    pop  ax
    ret

HandleBlockHit:
    push ax
    push bx
    push dx
    push si

    xor  ax, ax
    mov  al, [movement_y_fp+1]
    mov  dx, ax
    mov  ax, [movement_x_int]
    add  ax, 8
    push dx
    push ax
    call GetTile
    add  sp, 4
    mov  [hit_tile], al
    cmp  al, TILE_QUESTION_COIN
    je   .coin_block
    cmp  al, TILE_QUESTION_MUSHROOM
    je   .mushroom_block
    cmp  al, TILE_BRICK
    je   .brick_block
    jmp  near .done
.brick_block:
    cmp  byte [hero_form], 0
    jne  .break_brick
    jmp  near .done
.break_brick:
    mov  ax, TILE_SKY
    jmp  .change_tile
.coin_block:
    mov  ax, TILE_EMPTY_BLOCK
    push ax
    xor  ax, ax
    mov  al, [movement_y_fp+1]
    push ax
    mov  ax, [movement_x_int]
    add  ax, 8
    push ax
    call SetTileAt
    add  sp, 6
    mov  ax, 200
    push ax
    call AddScore
    add  sp, 2
    call AddCoin
    jmp  .done
.mushroom_block:
    mov  ax, TILE_EMPTY_BLOCK
.change_tile:
    push ax
    xor  ax, ax
    mov  al, [movement_y_fp+1]
    push ax
    mov  ax, [movement_x_int]
    add  ax, 8
    push ax
    call SetTileAt
    add  sp, 6
    cmp  byte [hit_tile], TILE_BRICK
    je   .brick_points
    mov  ax, [movement_x_int]
    add  ax, 8
    and  ax, 0FFF0h
    mov  [mushroom_x], ax
    xor  ax, ax
    mov  al, [movement_y_fp+1]
    and  ax, 0FFF0h
    sub  ax, 16
    mov  [mushroom_y], ax
    mov  byte [mushroom_active], 1
    mov  byte [mushroom_dir], 1
    jmp  .done
.brick_points:
    mov  ax, 50
    push ax
    call AddScore
    add  sp, 2
.done:
    pop  si
    pop  dx
    pop  bx
    pop  ax
    ret

AddCoin:
    cmp  byte [coin_count], 99
    jae  .extra
    inc  byte [coin_count]
    cmp  byte [coin_count], 100
    jb   .done
.extra:
    mov  byte [coin_count], 0
    cmp  byte [lives], 99
    jae  .done
    inc  byte [lives]
.done:
    ret

AddScore:
    push bp
    mov  bp, sp
    push ax
    push dx
    mov  ax, [bp+4]
    add  [score_low], ax
    adc  word [score_high], 0
    cmp  word [score_high], 15
    ja   .clamp
    jb   .done
    cmp  word [score_low], 423Fh
    jbe  .done
.clamp:
    mov  word [score_high], 15
    mov  word [score_low], 423Fh
.done:
    pop  dx
    pop  ax
    pop  bp
    ret

CheckFlagContact:
    push ax
    push bx
    push dx
    xor  ax, ax
    mov  al, [movement_y_fp+1]
    mov  bx, [movement_height]
    shr  bx, 1
    add  ax, bx
    mov  dx, ax
    mov  ax, [movement_x_int]
    add  ax, 8
    push dx
    push ax
    call GetTile
    add  sp, 4
    cmp  ax, TILE_FLAG
    jne  .done
    mov  byte [game_state], STATE_WIN_SEQUENCE
    mov  byte [win_frames], 0
    mov  ax, [movement_x_int]
    add  ax, 8
    and  ax, 0FFF0h
    sub  ax, 8
    mov  [win_target_x], ax
    xor  ax, ax
    mov  al, [movement_y_fp+1]
    add  ax, [movement_height]
    shr  ax, 1
    shr  ax, 1
    shr  ax, 1
    shr  ax, 1
    cmp  ax, 3
    jbe  .top_score
    cmp  ax, 4
    jbe  .score_2000
    cmp  ax, 5
    jbe  .score_800
    cmp  ax, 7
    jbe  .score_400
    mov  ax, 100
    jmp  .award
.top_score:
    mov  ax, 5000
    jmp  .award
.score_2000:
    mov  ax, 2000
    jmp  .award
.score_800:
    mov  ax, 800
    jmp  .award
.score_400:
    mov  ax, 400
.award:
    push ax
    call AddScore
    add  sp, 2
.done:
    pop  dx
    pop  bx
    pop  ax
    ret

AddLife:
    cmp  byte [lives], 99
    jae  .done
    inc  byte [lives]
.done:
    ret

RenderGameActors:
    push ax
    push bx
    push cx
    push dx
    push si
    push di
    mov  si, enemy_table
    mov  cx, ENEMY_COUNT
.loop:
    cmp  byte [si+E_ACTIVE], 0
    je   .next
    mov  ax, [si+E_X]
    sub  ax, [camera_x]
    cmp  ax, 320
    jae  .next
    cmp  ax, 0FFF0h
    ja   .next
    cmp  byte [si+E_STATE], E_FLAT
    je   .flat
    cmp  byte [si+E_STATE], E_SHELL
    je   .shell
    cmp  byte [si+E_STATE], E_SLIDE
    je   .shell
    cmp  byte [si+E_TYPE], E_KOOPA
    je   .koopa
    mov  ax, GoombaShape
    jmp  .draw_enemy
.koopa:
    mov  ax, KoopaShape
    jmp  .draw_enemy
.flat:
    mov  ax, GoombaFlatShape
    jmp  .draw_enemy
.shell:
    mov  ax, ShellShape
.draw_enemy:
    mov  bx, ax
    xor  ax, ax
    mov  al, [si+E_DIR]
    push ax
    mov  ax, bx
    push ax
    xor  ax, ax
    mov  al, [si+E_Y]
    push ax
    mov  ax, [si+E_X]
    sub  ax, [camera_x]
    push ax
    call DrawSprite
    add  sp, 8
.next:
    add  si, ENEMY_SIZE
    loop .loop
    cmp  byte [mushroom_active], 0
    je   .done
    xor  ax, ax
    push ax
    mov  ax, MushroomShape
    push ax
    mov  ax, [mushroom_y]
    push ax
    mov  ax, [mushroom_x]
    sub  ax, [camera_x]
    push ax
    call DrawSprite
    add  sp, 8
.done:
    pop  di
    pop  si
    pop  dx
    pop  cx
    pop  bx
    pop  ax
    ret

DrawMario:
    cmp  byte [invuln_ticks], 0
    je   .visible
    test byte [movement_frame], 1
    jnz  .done
.visible:
    cmp  byte [hero_form], 0
    je   .small
    xor  ax, ax
    mov  al, [movement_facing_left]
    push ax
    mov  ax, SuperMarioBottomShape
    push ax
    xor  ax, ax
    mov  al, [movement_y_fp+1]
    add  ax, 16
    push ax
    mov  ax, [movement_x_int]
    sub  ax, [camera_x]
    push ax
    call DrawSprite
    add  sp, 8
    xor  ax, ax
    mov  al, [movement_facing_left]
    push ax
    mov  ax, SuperMarioTopShape
    push ax
    xor  ax, ax
    mov  al, [movement_y_fp+1]
    push ax
    mov  ax, [movement_x_int]
    sub  ax, [camera_x]
    push ax
    call DrawSprite
    add  sp, 8
    ret
.small:
    call RenderMovement
.done:
    ret

DrawHUD:
    mov  byte [screen_row], 0
    mov  byte [screen_col], 0
    mov  byte [screen_color], 15
    mov  si, hud_score_text
    call ScreenPrint
    call BuildScoreString
    mov  byte [screen_row], 0
    mov  byte [screen_col], 6
    mov  byte [screen_color], 14
    mov  si, number_buffer
    call ScreenPrint
    mov  byte [screen_row], 0
    mov  byte [screen_col], 13
    mov  byte [screen_color], 15
    mov  si, hud_coin_text
    call ScreenPrint
    call BuildCoinString
    mov  byte [screen_row], 0
    mov  byte [screen_col], 19
    mov  byte [screen_color], 14
    mov  si, small_number_buffer
    call ScreenPrint
    mov  byte [screen_row], 0
    mov  byte [screen_col], 22
    mov  byte [screen_color], 15
    mov  si, hud_world_text
    call ScreenPrint
    mov  byte [screen_row], 0
    mov  byte [screen_col], 32
    mov  byte [screen_color], 15
    mov  si, hud_time_text
    call ScreenPrint
    mov  ax, [remaining_seconds]
    mov  di, small_number_buffer
    mov  bx, 3
    call NumberToFixedString
    mov  byte [screen_row], 0
    mov  byte [screen_col], 37
    mov  byte [screen_color], 14
    mov  si, small_number_buffer
    call ScreenPrint
    mov  byte [screen_row], 1
    mov  byte [screen_col], 0
    mov  byte [screen_color], 15
    mov  si, hud_lives_text
    call ScreenPrint
    xor  ax, ax
    mov  al, [lives]
    mov  di, small_number_buffer
    mov  bx, 2
    call NumberToFixedString
    mov  byte [screen_row], 1
    mov  byte [screen_col], 7
    mov  byte [screen_color], 14
    mov  si, small_number_buffer
    call ScreenPrint
    mov  byte [screen_row], 1
    mov  byte [screen_col], 12
    mov  byte [screen_color], 15
    mov  si, hud_health_text
    call ScreenPrint
    xor  ax, ax
    mov  al, [hero_form]
    inc  ax
    mov  di, small_number_buffer
    mov  bx, 1
    call NumberToFixedString
    mov  byte [screen_row], 1
    mov  byte [screen_col], 17
    mov  byte [screen_color], 12
    mov  si, small_number_buffer
    call ScreenPrint
    ret

DrawScoreLine:
    mov  byte [screen_row], 11
    mov  byte [screen_col], 9
    mov  byte [screen_color], 15
    mov  si, hud_score_text
    call ScreenPrint
    call BuildScoreString
    mov  byte [screen_row], 11
    mov  byte [screen_col], 15
    mov  byte [screen_color], 14
    mov  si, number_buffer
    call ScreenPrint
    ret

BuildScoreString:
    push word [score_high]
    push word [score_low]
    call BuildScoreFrom
    add  sp, 4
    ret

; BuildScoreFrom(low, high): 32-bit value -> 6 ASCII digits in number_buffer
;   Inputs [bp+4]=low word, [bp+6]=high word.   Changes: no registers
BuildScoreFrom:
    push bp
    mov  bp, sp
    push ax
    push bx
    push cx
    push dx
    push di
    mov  ax, [bp+4]
    mov  [score_work_low], ax
    mov  ax, [bp+6]
    mov  [score_work_hi], ax
    mov  di, number_buffer+5
    mov  byte [number_buffer+6], 0
    mov  cx, 6
.loop:
    mov  ax, [score_work_hi]
    xor  dx, dx
    mov  bx, 10
    div  bx
    mov  [score_work_hi], ax
    mov  ax, [score_work_low]
    div  bx
    mov  [score_work_low], ax
    add  dl, '0'
    mov  [di], dl
    dec  di
    loop .loop
    pop  di
    pop  dx
    pop  cx
    pop  bx
    pop  ax
    pop  bp
    ret

BuildCoinString:
    xor  ax, ax
    mov  al, [coin_count]
    mov  di, small_number_buffer
    mov  bx, 2
    call NumberToFixedString
    ret

NumberToFixedString:
    push ax
    push bx
    push cx
    push dx
    push di
    mov  cx, bx
    add  di, bx
    mov  byte [di], 0
    dec  di
.loop:
    xor  dx, dx
    mov  bx, 10
    div  bx
    add  dl, '0'
    mov  [di], dl
    dec  di
    loop .loop
    pop  di
    pop  dx
    pop  cx
    pop  bx
    pop  ax
    ret

ScreenPrint:
    push ax
    push bx
    push dx
    push si
    mov  ah, 02h
    xor  bh, bh
    mov  dh, [screen_row]
    mov  dl, [screen_col]
    int  10h
.next:
    lodsb
    test al, al
    jz   .done
    mov  ah, 0Eh
    xor  bh, bh
    mov  bl, [screen_color]
    int  10h
    jmp  .next
.done:
    pop  si
    pop  dx
    pop  bx
    pop  ax
    ret

ClearScreen:
    push ax
    mov  ax, 1
    push ax
    call ClearFrame
    add  sp, 2
    call CopyFrame
    pop  ax
    ret

DrawDeathScene:
    mov  word [screen_key], 0FFFFh
    mov  ax, 1
    push ax
    call ClearFrame
    add  sp, 2
    call DrawMario
    call CopyFrame
    mov  byte [screen_row], 10
    mov  byte [screen_col], 13
    mov  byte [screen_color], 12
    mov  si, dying_text
    call ScreenPrint
    ret

; ============================================================================
; STATIC SCREENS  (each is drawn into the frame buffer, then copied once)
; ============================================================================

; ----------------------------------------------------------------------------
; DrawTitleScreen
; Purpose : brick frame, sky, logo "SUPER MARIO / E N G I N E", START/EXIT
;           menu box (yellow = selected, with a ">" marker), grass + dirt
;           strip with Mario, a Goomba and the team line.
; Inputs  : menu_choice (0 = START, 1 = EXIT)    Outputs: video memory
; Changes : no registers
; ----------------------------------------------------------------------------
DrawTitleScreen:
    push ax
    push bx
    push cx

    CLEAR_FRAME COLOR_SKY

    xor  bx, bx                  ; top and bottom brick rows (20 tiles each)
.brick_rows:
    mov  cl, 4
    mov  ax, TILE_BRICK
    push ax
    xor  ax, ax
    push ax
    mov  ax, bx
    shl  ax, cl
    push ax
    call DrawTile
    add  sp, 6
    mov  ax, TILE_BRICK
    push ax
    mov  ax, 176
    push ax
    mov  ax, bx
    shl  ax, cl
    push ax
    call DrawTile
    add  sp, 6
    inc  bx
    cmp  bx, 20
    jb   .brick_rows

    mov  bx, 1                   ; left and right brick columns (rows 1..10)
.brick_columns:
    mov  cl, 4
    mov  ax, TILE_BRICK
    push ax
    mov  ax, bx
    shl  ax, cl
    push ax
    xor  ax, ax
    push ax
    call DrawTile
    add  sp, 6
    mov  ax, TILE_BRICK
    push ax
    mov  ax, bx
    shl  ax, cl
    push ax
    mov  ax, 304
    push ax
    call DrawTile
    add  sp, 6
    inc  bx
    cmp  bx, 11
    jb   .brick_columns

    FILL_RECT 16, 160, 288, 4, 10        ; grass
    FILL_RECT 16, 164, 288, 12, 6        ; dirt

    xor  ax, ax                          ; Mario on the left, Goomba on the right
    push ax
    mov  ax, MarioStandShape
    push ax
    mov  ax, 144
    push ax
    mov  ax, 40
    push ax
    call DrawSprite
    add  sp, 8
    xor  ax, ax
    push ax
    mov  ax, GoombaShape
    push ax
    mov  ax, 144
    push ax
    mov  ax, 250
    push ax
    call DrawSprite
    add  sp, 8

    OUTLINE_TEXT 72, 42, 2, REDORANGE, title_logo_text
    mov  word [text_spacing], 8          ; wide letter spacing for "E N G I N E"
    CENTER_TEXT 72, 1, 15, title_engine_text
    mov  word [text_spacing], 0

    FILL_RECT 96, 100, 128, 52, 15       ; menu box: white frame, black inside
    FILL_RECT 98, 102, 124, 48, 0
    cmp  byte [menu_choice], 0
    jne  .exit_selected
    DRAW_TEXT 108, 112, 1, 14, arrow_text
    DRAW_TEXT 124, 112, 1, 14, start_game_text
    DRAW_TEXT 124, 132, 1, 15, exit_game_text
    jmp  .menu_done
.exit_selected:
    DRAW_TEXT 124, 112, 1, 15, start_game_text
    DRAW_TEXT 108, 132, 1, 14, arrow_text
    DRAW_TEXT 124, 132, 1, 14, exit_game_text
.menu_done:
    CENTER_TEXT 166, 1, 15, team_text

    call CopyFrame
    pop  cx
    pop  bx
    pop  ax
    ret

; ----------------------------------------------------------------------------
; DrawLifeLostScreen
; Purpose : black screen: "WORLD 1-1", Mario icon (2x) with "x lives",
;           and "LIVES LEFT" in yellow.
; Inputs  : lives        Outputs: video memory        Changes: no registers
; ----------------------------------------------------------------------------
DrawLifeLostScreen:
    push ax
    push bx

    CLEAR_FRAME 0
    CENTER_TEXT 36, 2, 15, world_text

    mov  ax, 2                           ; Mario icon, scaled x2
    push ax
    mov  ax, MarioStandShape
    push ax
    mov  ax, 80
    push ax
    mov  ax, 60
    push ax
    call DrawSpriteScaled
    add  sp, 8

    mov  ax, line_buffer                 ; "x  N"
    APPEND_TEXT times_text
    xor  bx, bx
    mov  bl, [lives]
    APPEND_NUM
    DRAW_TEXT 160, 88, 2, 15, line_buffer

    CENTER_TEXT 148, 2, 14, lives_left_text

    call CopyFrame
    pop  bx
    pop  ax
    ret

; ----------------------------------------------------------------------------
; DrawLevelCompleteScreen
; Purpose : navy screen with a yellow frame listing SCORE (before bonus),
;           COINS, TIME LEFT x 50, TIME BONUS and FINAL SCORE.
; Inputs  : win_score_low/high, win_bonus, remaining_seconds, coin_count,
;           score_low/high                 Outputs: video memory
; Changes : no registers
; ----------------------------------------------------------------------------
DrawLevelCompleteScreen:
    push ax
    push bx

    CLEAR_FRAME NAVY_COLOR
    FILL_RECT 16, 16, 288, 168, 14
    FILL_RECT 18, 18, 284, 164, NAVY_COLOR
    CENTER_TEXT 36, 2, 14, level_complete_text

    DRAW_TEXT 56, 70, 1, 15, lbl_score
    push word [win_score_high]
    push word [win_score_low]
    call BuildScoreFrom
    add  sp, 4
    DRAW_TEXT 160, 70, 1, 15, number_buffer

    DRAW_TEXT 56, 88, 1, 15, lbl_coins
    mov  ax, line_buffer
    APPEND_TEXT times_one_text
    xor  bx, bx
    mov  bl, [coin_count]
    APPEND_NUM
    DRAW_TEXT 160, 88, 1, 15, line_buffer

    DRAW_TEXT 56, 106, 1, 15, lbl_time_left
    mov  ax, line_buffer                 ; "187  x 50 = 9350"
    mov  bx, [remaining_seconds]
    APPEND_NUM
    APPEND_TEXT times_fifty_text
    mov  bx, [win_bonus]
    APPEND_NUM
    DRAW_TEXT 160, 106, 1, 15, line_buffer

    DRAW_TEXT 56, 124, 1, 15, lbl_time_bonus
    mov  ax, line_buffer                 ; "+ 9350"
    APPEND_TEXT plus_text
    mov  bx, [win_bonus]
    APPEND_NUM
    DRAW_TEXT 160, 124, 1, 15, line_buffer

    DRAW_TEXT 56, 142, 1, 15, lbl_final_score
    call BuildScoreString
    DRAW_TEXT 160, 142, 1, 14, number_buffer

    CENTER_TEXT 168, 1, 10, press_enter_continue

    call CopyFrame
    pop  bx
    pop  ax
    ret

; ----------------------------------------------------------------------------
; DrawGameOverScreen
; Purpose : black screen with a red frame: spaced "G A M E  O V E R",
;           final score, coins and time, and the ENTER hint.
; Inputs  : score_low/high, coin_count, remaining_seconds
; Outputs : video memory        Changes: no registers
; ----------------------------------------------------------------------------
DrawGameOverScreen:
    push ax
    push bx
    push di

    CLEAR_FRAME 0
    FILL_RECT 30, 26, 260, 150, REDORANGE
    FILL_RECT 32, 28, 256, 146, 0

    mov  word [text_spacing], 8
    CENTER_TEXT 62, 2, REDORANGE, game_over_text
    mov  word [text_spacing], 0

    call BuildScoreString
    mov  ax, line_buffer                 ; "Final Score: 001250"
    APPEND_TEXT final_score_text
    APPEND_TEXT number_buffer
    CENTER_TEXT 99, 1, 15, line_buffer

    mov  ax, line_buffer                 ; "Coins: 12     Time: 000"
    APPEND_TEXT coins_label_text
    xor  bx, bx
    mov  bl, [coin_count]
    APPEND_NUM
    APPEND_TEXT time_label_text
    push ax                              ; keep the destination pointer
    mov  ax, [remaining_seconds]
    mov  di, small_number_buffer
    mov  bx, 3                           ; time always shown as 3 digits (000)
    call NumberToFixedString
    pop  ax
    APPEND_TEXT small_number_buffer
    CENTER_TEXT 119, 1, 14, line_buffer

    CENTER_TEXT 149, 1, 10, press_enter_title

    call CopyFrame
    pop  di
    pop  bx
    pop  ax
    ret

GameExitStep:
    ret

GameStateTable:
    dw TitleStep
    dw PlayingStep
    dw PausedStep
    dw DyingStep
    dw LifeLostStep
    dw WinSequenceStep
    dw LevelCompleteStep
    dw GameOverStep
    dw GameExitStep

screen_row db 0
screen_col db 0
screen_color db 15
game_state db STATE_TITLE
menu_choice db 0
menu_latch db 0
enter_latch db 0
pause_latch db 0
escape_latch db 0
hero_form db 0
invuln_ticks db 0
stomp_chain db 0
lives db 3
coin_count db 0
score_low dw 0
score_high dw 0
previous_feet_y dw 0
death_frames db 0
life_lost_frames db 0
win_frames db 0
win_target_x dw 0
mushroom_active db 0
mushroom_dir db 1
mushroom_x dw 0
mushroom_y dw 0
movement_height dw 16
coin_row dw 0
coin_end_row dw 0
coin_col dw 0
coin_end_col dw 0
coin_start_col dw 0
mushroom_fall dw 0
win_bonus dw 0
win_score_low dw 0
win_score_high dw 0
hit_tile db 0
enemy_table times ENEMY_COUNT*ENEMY_SIZE db 0
score_work_hi dw 0
number_buffer times 7 db 0
small_number_buffer times 4 db 0
score_work_low dw 0
stomp_scores dw 100,200,400,500,800,1000,2000,4000,5000,8000

paused_text db 'PAUSED - PRESS P TO RESUME',0
dying_text db 'MARIO LOST A LIFE',0
hud_score_text db 'SCORE:',0
hud_coin_text db 'COIN:',0
hud_world_text db 'WORLD:1-1',0
hud_time_text db 'TIME:',0
hud_lives_text db 'LIVES:',0
hud_health_text db 'HP:',0

; ---- text for the new screens ------------------------------------------------
title_logo_text      db 'SUPER MARIO',0
title_engine_text    db 'ENGINE',0
start_game_text      db 'START GAME',0
exit_game_text       db 'EXIT',0
arrow_text           db '>',0
team_text            db ' Umer, Rehan, Nafia',0    ; <-- put your own group / names here
world_text           db 'WORLD 1-1',0
times_text           db 'x  ',0
lives_left_text      db 'LIVES LEFT',0
level_complete_text  db 'LEVEL COMPLETE!',0
lbl_score            db 'SCORE',0
lbl_coins            db 'COINS',0
lbl_time_left        db 'TIME LEFT',0
lbl_time_bonus       db 'TIME BONUS',0
lbl_final_score      db 'FINAL SCORE',0
times_one_text       db 'x ',0
times_fifty_text     db '  x 50 = ',0
plus_text            db '+ ',0
press_enter_continue db 'Press ENTER to continue',0
game_over_text       db 'GAME OVER',0
final_score_text     db 'Final Score: ',0
coins_label_text     db 'Coins: ',0
time_label_text      db '     Time: ',0
press_enter_title    db 'Press ENTER for the title',0
