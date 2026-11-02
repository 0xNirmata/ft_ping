# ============================================================================ #
#                                                                              #
#                              ft_ping — Makefile                              #
#                                                                              #
# ============================================================================ #

NAME        := ft_ping

# ---------------------------------------------------------------------------- #
#  Compilateur & flags                                                         #
# ---------------------------------------------------------------------------- #
CC          := cc
CFLAGS      := -Wall -Wextra -Werror -std=gnu11 -g3
CPPFLAGS    := -Iinclude -MMD -MP -D_POSIX_C_SOURCE=200809L -D_DARWIN_C_SOURCE
LDFLAGS     :=
LDLIBS      := -lm

# Mode debug : `make DEBUG=1`
ifeq ($(DEBUG),1)
    CFLAGS  += -O0 -fsanitize=address,undefined
    LDFLAGS += -fsanitize=address,undefined
    CPPFLAGS += -DDEBUG
else
    CFLAGS  += -O2
endif

# Packets leave with TTL 1 : `make TTL_TEST=1`
ifeq ($(TTL_TEST),1)
    CPPFLAGS += -DTTL_TEST
endif

# ---------------------------------------------------------------------------- #
#  Arborescence                                                                #
# ---------------------------------------------------------------------------- #
SRC_DIR     := src
INC_DIR     := include
OBJ_DIR     := build
DEP_DIR     := $(OBJ_DIR)

# ---------------------------------------------------------------------------- #
#  Sources                                                                     #
# ---------------------------------------------------------------------------- #
SRCS        := $(shell find $(SRC_DIR) -name '*.c' 2>/dev/null)
OBJS        := $(SRCS:$(SRC_DIR)/%.c=$(OBJ_DIR)/%.o)
DEPS        := $(OBJS:.o=.d)

# Unit tests (tests/*.c bring their own main)
TEST_NAME   := ft_ping_tests
TEST_DIR    := tests
TEST_SRCS   := $(wildcard $(TEST_DIR)/*.c)
TEST_OBJS   := $(TEST_SRCS:$(TEST_DIR)/%.c=$(OBJ_DIR)/tests/%.o)
LIB_OBJS    := $(filter-out $(OBJ_DIR)/main.o,$(OBJS))
DEPS        += $(TEST_OBJS:.o=.d)

# Records the compile flags so a flag change rebuilds every object
FLAGS_STAMP := $(OBJ_DIR)/.flags

# ---------------------------------------------------------------------------- #
#  Couleurs                                                                    #
# ---------------------------------------------------------------------------- #
GREEN       := \033[0;32m
YELLOW      := \033[0;33m
CYAN        := \033[0;36m
RED         := \033[0;31m
RESET       := \033[0m

# ---------------------------------------------------------------------------- #
#  Règles principales                                                          #
# ---------------------------------------------------------------------------- #
.PHONY: all clean fclean re debug ttltest test setcap help FORCE

all: $(NAME)

FORCE:

$(FLAGS_STAMP): FORCE
	@mkdir -p $(dir $@)
	@printf '%s\n' '$(CC) $(CFLAGS) $(CPPFLAGS) $(LDFLAGS) $(LDLIBS)' > $@.tmp
	@if cmp -s $@.tmp $@; then rm -f $@.tmp; else mv $@.tmp $@; fi

$(NAME): $(OBJS) $(FLAGS_STAMP)
	@printf "$(CYAN)→ Linking $(NAME)$(RESET)\n"
	@$(CC) $(LDFLAGS) $(OBJS) $(LDLIBS) -o $@
	@printf "$(GREEN)✓ $(NAME) built successfully$(RESET)\n"

$(OBJ_DIR)/%.o: $(SRC_DIR)/%.c $(FLAGS_STAMP)
	@mkdir -p $(dir $@)
	@printf "$(YELLOW)→ Compiling$(RESET) %s\n" "$<"
	@$(CC) $(CFLAGS) $(CPPFLAGS) -c $< -o $@

$(OBJ_DIR)/tests/%.o: $(TEST_DIR)/%.c $(FLAGS_STAMP)
	@mkdir -p $(dir $@)
	@printf "$(YELLOW)→ Compiling$(RESET) %s\n" "$<"
	@$(CC) $(CFLAGS) $(CPPFLAGS) -c $< -o $@

$(TEST_NAME): $(LIB_OBJS) $(TEST_OBJS) $(FLAGS_STAMP)
	@printf "$(CYAN)→ Linking $(TEST_NAME)$(RESET)\n"
	@$(CC) $(LDFLAGS) $(LIB_OBJS) $(TEST_OBJS) $(LDLIBS) -o $@

test: $(TEST_NAME)
	@./$(TEST_NAME)

clean:
	@printf "$(RED)→ Removing build objects$(RESET)\n"
	@rm -rf $(OBJ_DIR)

fclean: clean
	@printf "$(RED)→ Removing $(NAME)$(RESET)\n"
	@rm -f $(NAME) $(TEST_NAME)

re: fclean all

# ---------------------------------------------------------------------------- #
#  Cibles utilitaires                                                          #
# ---------------------------------------------------------------------------- #

debug:
	@$(MAKE) --no-print-directory DEBUG=1

ttltest:
	@$(MAKE) --no-print-directory TTL_TEST=1

setcap: $(NAME)
	@printf "$(CYAN)→ Granting CAP_NET_RAW to $(NAME)$(RESET)\n"
	@sudo setcap cap_net_raw+ep ./$(NAME)
	@printf "$(GREEN)✓ You can now run ./$(NAME) without sudo$(RESET)\n"

help:
	@printf "$(CYAN)ft_ping — available targets:$(RESET)\n"
	@printf "  $(GREEN)make$(RESET)          — build $(NAME)\n"
	@printf "  $(GREEN)make clean$(RESET)    — remove object files\n"
	@printf "  $(GREEN)make fclean$(RESET)   — remove objects + binary\n"
	@printf "  $(GREEN)make re$(RESET)       — full rebuild\n"
	@printf "  $(GREEN)make debug$(RESET)    — build with -g3 + asan + ubsan + debug logs (-DDEBUG)\n"
	@printf "  $(GREEN)make ttltest$(RESET)  — build with packets sent at TTL 1 (-DTTL_TEST)\n"
	@printf "  $(GREEN)make test$(RESET)     — build and run the unit tests ($(TEST_NAME))\n"
	@printf "  $(GREEN)make setcap$(RESET)   — allow running without sudo\n"
	@printf "  $(GREEN)make help$(RESET)     — show this message\n"

# ---------------------------------------------------------------------------- #
#  Inclusion des dépendances auto-générées (-MMD -MP)                          #
#    → garantit la recompilation en cas de modification d'un .h                #
# ---------------------------------------------------------------------------- #
-include $(DEPS)
