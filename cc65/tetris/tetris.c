#define PPU_CTRL   (*(volatile unsigned char*)0x2000)
#define PPU_MASK   (*(volatile unsigned char*)0x2001)
#define PPU_STATUS (*(volatile unsigned char*)0x2002)
#define PPU_SCROLL (*(volatile unsigned char*)0x2005)
#define PPU_ADDR   (*(volatile unsigned char*)0x2006)
#define PPU_DATA   (*(volatile unsigned char*)0x2007)
#define JOY1       (*(volatile unsigned char*)0x4016)

#define WIDTH 10
#define HEIGHT 20
#define VRAM_QUEUE_SIZE 16
#define EMPTY 0
#define BLOCK 1
#define WALL 2

extern unsigned char nmi_count;

static unsigned char board[WIDTH * HEIGHT];
static unsigned char dirty[WIDTH * HEIGHT];
static unsigned char piece_type;
static unsigned char piece_rotation;
static unsigned char next_type;
static signed char piece_x;
static signed char piece_y;
static unsigned char score;
static unsigned char lines;
static unsigned char game_state;
static unsigned char gravity;
static unsigned char render_cursor;
static unsigned char old_joy;
static unsigned char joy;
static unsigned char score_shown;
static unsigned char lines_shown;
static unsigned char blink;
static unsigned char preview_type;
static unsigned char preview_target;
static unsigned char preview_cursor;
static unsigned char render_budget;

volatile unsigned char vram_head;
volatile unsigned char vram_tail;
volatile unsigned char vram_addr_hi[VRAM_QUEUE_SIZE];
volatile unsigned char vram_addr_lo[VRAM_QUEUE_SIZE];
volatile unsigned char vram_tile[VRAM_QUEUE_SIZE];

static const unsigned int shape[7][4] = {
    {0x0f00, 0x2222, 0x00f0, 0x4444},
    {0x0660, 0x0660, 0x0660, 0x0660},
    {0x0e40, 0x4c40, 0x4e00, 0x4640},
    {0x0e80, 0xc440, 0x2e00, 0x88c0},
    {0x0e20, 0x2260, 0x8e00, 0xc880},
    {0x06c0, 0x4620, 0x06c0, 0x4620},
    {0x0c60, 0x2640, 0x0c60, 0x2640}
};

static unsigned char random_seed;

static void draw_next(void);

static void wait_vblank(void)
{
    unsigned char n = nmi_count;
    while (nmi_count == n) {}
}

static void ppu_address(unsigned int address)
{
    (void)PPU_STATUS;
    PPU_ADDR = (unsigned char)(address >> 8);
    PPU_ADDR = (unsigned char)address;
}

static void set_tile(unsigned char x, unsigned char y, unsigned char tile)
{
    ppu_address((unsigned int)0x2000 + (unsigned int)y * 32 + x);
    PPU_DATA = tile;
}

static unsigned char set_tile_budgeted(unsigned char x, unsigned char y,
                                       unsigned char tile)
{
    unsigned char index = vram_head;
    unsigned char next = (unsigned char)((index + 1) & (VRAM_QUEUE_SIZE - 1));
    unsigned int address;

    if (!render_budget || next == vram_tail) return 0;
    address = (unsigned int)0x2000 + (unsigned int)y * 32 + x;
    vram_addr_hi[index] = (unsigned char)(address >> 8);
    vram_addr_lo[index] = (unsigned char)address;
    vram_tile[index] = tile;
    vram_head = next;
    --render_budget;
    return 1;
}

static void write_text(unsigned char x, unsigned char y,
                       const unsigned char* text)
{
    while (*text) {
        unsigned char ch = *text++;
        if (ch >= 'A' && ch <= 'Z') set_tile(x++, y, (unsigned char)(ch - 'A' + 3));
        else if (ch >= '0' && ch <= '9') set_tile(x++, y, (unsigned char)(ch - '0' + 29));
        else if (ch == ':') set_tile(x++, y, 39);
        else if (ch == '.') set_tile(x++, y, 40);
        else set_tile(x++, y, 0);
    }
}

static void draw_static_screen(void)
{
    unsigned char x;
    unsigned char y;
    unsigned int i;

    PPU_CTRL = 0;
    PPU_MASK = 0;
    ppu_address(0x3f00);
    PPU_DATA = 0x0f;
    PPU_DATA = 0x10;
    PPU_DATA = 0x20;
    PPU_DATA = 0x30;
    ppu_address(0x3f10);
    PPU_DATA = 0x0f;
    PPU_DATA = 0x10;
    PPU_DATA = 0x20;
    PPU_DATA = 0x30;

    ppu_address(0x2000);
    for (i = 0; i < 960; ++i) PPU_DATA = 0;
    ppu_address(0x23c0);
    for (i = 0; i < 64; ++i) PPU_DATA = 0;

    write_text(7, 2, (const unsigned char*)"TETRIS");
    write_text(18, 5, (const unsigned char*)"SCORE");
    write_text(19, 7, (const unsigned char*)"000");
    write_text(18, 10, (const unsigned char*)"LINES");
    write_text(19, 12, (const unsigned char*)"000");
    write_text(18, 15, (const unsigned char*)"NEXT");
    write_text(6, 26, (const unsigned char*)"PRESS START");

    for (y = 3; y < 24; ++y) {
        set_tile(4, y, WALL);
        set_tile(15, y, WALL);
    }
    for (x = 4; x < 16; ++x) {
        set_tile(x, 23, WALL);
    }
    PPU_SCROLL = 0;
    PPU_SCROLL = 0;
    PPU_CTRL = 0x80;
    PPU_MASK = 0x0a;
}

static unsigned char button(unsigned char mask)
{
    return (unsigned char)((joy & mask) && !(old_joy & mask));
}

static void read_controller(void)
{
    unsigned char i;
    old_joy = joy;
    joy = 0;
    JOY1 = 1;
    JOY1 = 0;
    for (i = 0; i < 8; ++i) {
        joy |= (unsigned char)((JOY1 & 1) << i);
    }
}

static unsigned int rotated_shape(unsigned char rotation)
{
    return shape[piece_type][rotation & 3];
}

static void mark_all_dirty(void)
{
    unsigned int i;
    for (i = 0; i < WIDTH * HEIGHT; ++i) dirty[i] = 1;
}

static void mark_piece_dirty(void)
{
    unsigned int mask = rotated_shape(piece_rotation);
    unsigned char row;
    unsigned char col;
    for (row = 0; row < 4; ++row) {
        for (col = 0; col < 4; ++col) {
            signed char bx;
            signed char by;
            if (!(mask & (0x8000u >> (row * 4 + col)))) continue;
            bx = piece_x + (signed char)col;
            by = piece_y + (signed char)row;
            if (bx >= 0 && bx < WIDTH && by >= 0 && by < HEIGHT) {
                dirty[(unsigned char)by * WIDTH + (unsigned char)bx] = 1;
            }
        }
    }
}

static unsigned char collides(signed char x, signed char y,
                              unsigned char rotation)
{
    unsigned int mask = rotated_shape(rotation);
    unsigned char row;
    unsigned char col;

    for (row = 0; row < 4; ++row) {
        for (col = 0; col < 4; ++col) {
            if (mask & (0x8000u >> (row * 4 + col))) {
                signed char bx = x + (signed char)col;
                signed char by = y + (signed char)row;
                if (bx < 0 || bx >= WIDTH || by >= HEIGHT) return 1;
                if (by >= 0 && board[(unsigned char)by * WIDTH + (unsigned char)bx]) return 1;
            }
        }
    }
    return 0;
}

static void spawn_piece(void)
{
    piece_type = next_type;
    random_seed = (unsigned char)(random_seed * 5 + 1);
    next_type = random_seed % 7;
    piece_rotation = 0;
    piece_x = 3;
    piece_y = 0;
    if (collides(piece_x, piece_y, piece_rotation)) game_state = 2;
}

static void lock_piece(void)
{
    unsigned int mask = rotated_shape(piece_rotation);
    unsigned char row;
    unsigned char col;

    for (row = 0; row < 4; ++row) {
        for (col = 0; col < 4; ++col) {
            if (mask & (0x8000u >> (row * 4 + col))) {
                signed char bx = piece_x + (signed char)col;
                signed char by = piece_y + (signed char)row;
                if (by >= 0 && by < HEIGHT && bx >= 0 && bx < WIDTH) {
                    unsigned char index = (unsigned char)by * WIDTH + (unsigned char)bx;
                    board[index] = BLOCK;
                    dirty[index] = 1;
                }
            }
        }
    }

    row = 0;
    while (row < HEIGHT) {
        unsigned char col_check;
        unsigned char full = 1;
        for (col_check = 0; col_check < WIDTH; ++col_check) {
            if (board[(unsigned char)row * WIDTH + col_check] == EMPTY) full = 0;
        }
        if (full) {
            signed char move_row;
            for (move_row = (signed char)row; move_row > 0; --move_row) {
                for (col_check = 0; col_check < WIDTH; ++col_check) {
                    board[(unsigned char)move_row * WIDTH + col_check] =
                        board[((unsigned char)move_row - 1) * WIDTH + col_check];
                }
            }
            for (col_check = 0; col_check < WIDTH; ++col_check) board[col_check] = EMPTY;
            ++lines;
            if (score < 250) score += 10;
            mark_all_dirty();
        } else {
            ++row;
        }
    }
    spawn_piece();
}

static void render_board(void)
{
    unsigned char scanned = 0;
    while (scanned < 40 && render_budget) {
        unsigned char index = render_cursor++;
        unsigned char value;
        if (render_cursor >= WIDTH * HEIGHT) render_cursor = 0;
        ++scanned;
        if (dirty[index]) {
            unsigned char row = index / WIDTH;
            unsigned char col = index % WIDTH;
            value = board[index];
            if (game_state == 1 || game_state == 3) {
                signed char dx = (signed char)col - piece_x;
                signed char dy = (signed char)row - piece_y;
                if (dx >= 0 && dx < 4 && dy >= 0 && dy < 4 &&
                    (rotated_shape(piece_rotation) &
                     (0x8000u >> ((unsigned char)dy * 4 + (unsigned char)dx)))) {
                    value = BLOCK;
                }
            }
            if (!set_tile_budgeted((unsigned char)(5 + index % WIDTH),
                                   (unsigned char)(3 + index / WIDTH),
                                   value == BLOCK ? BLOCK : EMPTY)) {
                break;
            }
            dirty[index] = 0;
        }
    }
}

static unsigned char draw_number(unsigned char x, unsigned char y,
                                 unsigned char value)
{
    unsigned char digits[3];
    digits[0] = value / 100;
    digits[1] = (value / 10) % 10;
    digits[2] = value % 10;
    if (!set_tile_budgeted(x, y, (unsigned char)(29 + digits[0]))) return 0;
    if (!set_tile_budgeted((unsigned char)(x + 1), y,
                           (unsigned char)(29 + digits[1]))) return 0;
    if (!set_tile_budgeted((unsigned char)(x + 2), y,
                           (unsigned char)(29 + digits[2]))) return 0;
    return 1;
}

static void draw_next(void)
{
    if (preview_target != next_type) {
        preview_target = next_type;
        preview_cursor = 0;
    }

    while (preview_cursor < 16 && render_budget) {
        unsigned char row = preview_cursor / 4;
        unsigned char col = preview_cursor % 4;
        unsigned char tile =
            shape[preview_target][0] & (0x8000u >> preview_cursor)
                ? BLOCK
                : EMPTY;
        if (!set_tile_budgeted((unsigned char)(19 + col),
                               (unsigned char)(17 + row), tile)) {
            break;
        }
        ++preview_cursor;
    }
    if (preview_cursor == 16) preview_type = preview_target;
}

static void start_game(void)
{
    unsigned int i;
    for (i = 0; i < WIDTH * HEIGHT; ++i) {
        board[i] = EMPTY;
    }
    mark_all_dirty();
    score = 0;
    lines = 0;
    gravity = 0;
    blink = 0;
    render_cursor = 0;
    score_shown = 0;
    lines_shown = 0;
    random_seed = 0x5d;
    next_type = random_seed % 7;
    preview_type = 255;
    preview_target = 255;
    preview_cursor = 0;
    spawn_piece();
    game_state = 1;
}

static void update_game(void)
{
    if (game_state == 3) {
        if (button(0x08)) game_state = 1;
        return;
    }
    if (game_state != 1) return;
    if (button(0x08)) {
        game_state = 3;
        return;
    }

    if ((button(0x40) || ((joy & 0x40) && (blink & 3) == 0)) &&
        !collides(piece_x - 1, piece_y, piece_rotation)) --piece_x;
    if ((button(0x80) || ((joy & 0x80) && (blink & 3) == 0)) &&
        !collides(piece_x + 1, piece_y, piece_rotation)) ++piece_x;
    if (button(0x10)) {
        unsigned char next_rotation = (unsigned char)((piece_rotation + 1) & 3);
        if (!collides(piece_x, piece_y, next_rotation)) piece_rotation = next_rotation;
    }
    if (joy & 0x20) {
        if ((blink & 7) == 0) {
            gravity = 0;
            if (!collides(piece_x, piece_y + 1, piece_rotation)) ++piece_y;
            else lock_piece();
        }
    } else {
        ++gravity;
        if (gravity >= 30) {
            gravity = 0;
            if (!collides(piece_x, piece_y + 1, piece_rotation)) ++piece_y;
            else lock_piece();
        }
    }
    if (button(0x01)) {
        while (!collides(piece_x, piece_y + 1, piece_rotation)) ++piece_y;
        lock_piece();
    }
    ++blink;
}

int main(void)
{
    nmi_count = 0;
    game_state = 0;
    piece_type = 0;
    piece_rotation = 0;
    piece_x = 3;
    piece_y = 0;
    gravity = 0;
    blink = 0;
    render_cursor = 0;
    joy = 0;
    old_joy = 0;
    score = 0;
    lines = 0;
    score_shown = 0;
    lines_shown = 0;
    preview_type = 255;
    preview_target = 255;
    preview_cursor = 0;
    render_budget = 0;
    vram_head = 0;
    vram_tail = 0;
    {
        unsigned int i;
        for (i = 0; i < WIDTH * HEIGHT; ++i) {
            board[i] = EMPTY;
            dirty[i] = 0;
        }
    }
    draw_static_screen();

    for (;;) {
        wait_vblank();
        render_budget = 4;
        if ((game_state == 1 || game_state == 3) &&
            preview_type != next_type) {
            draw_next();
        } else if (score != score_shown) {
            if (draw_number(19, 7, score)) score_shown = score;
        } else if (lines != lines_shown) {
            if (draw_number(19, 12, lines)) lines_shown = lines;
        } else {
            render_board();
        }
        read_controller();
        if (game_state == 1 || game_state == 3) mark_piece_dirty();
        if (game_state == 0) {
            if (button(0x08)) start_game();
        } else if (game_state == 2) {
            if (button(0x08)) start_game();
        } else {
            update_game();
        }
        if (game_state == 1 || game_state == 3) mark_piece_dirty();
    }
}
