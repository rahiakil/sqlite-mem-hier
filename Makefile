CXX      ?= g++
CXXFLAGS ?= -std=c++17 -Wall -Wextra -O2 -fPIC
INCLUDES  = -Iinclude

# Use bundled SQLite amalgamation if system headers are missing
ifneq ($(wildcard /usr/include/sqlite3.h),)
  SQLITE3_CFLAGS :=
  SQLITE3_LIBS   := -lsqlite3
else
  INCLUDES        += -Ivendor
  SQLITE3_CFLAGS  := -DSQLITE_THREADSAFE=1 -DSQLITE_ENABLE_FTS5
  SQLITE3_SRC     := vendor/sqlite3.c
  SQLITE3_LIBS    := -lpthread -ldl
endif

LDFLAGS   = $(SQLITE3_LIBS)

# Opt-in AVX2: make AVX2=1 (auto-detecting compiler support can crash on CPUs without AVX2)
ifeq ($(AVX2),1)
  CXXFLAGS += -mavx2 -mfma -DHAVE_AVX2=1
endif

CORE_SRCS = src/types.cpp \
            src/simd_distance.cpp \
            src/lru_cache.cpp \
            src/hnsw_index.cpp \
            src/memory_store.cpp \
            src/query_engine.cpp

CORE_OBJS = $(CORE_SRCS:.cpp=.o)
SQLITE_OBJ = $(BUILD_DIR)/sqlite3.o

BUILD_DIR = build
LIB       = $(BUILD_DIR)/libmemhier.a
EXT       = $(BUILD_DIR)/memhier.so
TESTS     = $(BUILD_DIR)/test_simd $(BUILD_DIR)/test_cache $(BUILD_DIR)/test_hnsw
EXAMPLE   = $(BUILD_DIR)/basic_search

.PHONY: all clean test example

all: $(LIB) $(EXT) $(EXAMPLE)

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

%.o: %.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $(INCLUDES) -c $< -o $@

$(LIB): $(CORE_OBJS) | $(BUILD_DIR)
	ar rcs $@ $(CORE_OBJS)

ifdef SQLITE3_SRC
$(SQLITE_OBJ): $(SQLITE3_SRC) | $(BUILD_DIR)
	$(CC) -O2 -fPIC $(INCLUDES) $(SQLITE3_CFLAGS) -c $< -o $@
SQLITE_LINK = $(SQLITE_OBJ)
# Extension resolves SQLite symbols at load time — do not embed sqlite3.o
EXT_SQLITE_LINK :=
else
SQLITE_LINK =
EXT_SQLITE_LINK = $(SQLITE3_LIBS)
endif

$(EXT): src/extension/memhier_sqlite.cpp $(LIB) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $(INCLUDES) -shared $< $(LIB) $(EXT_SQLITE_LINK) $(LDFLAGS) -o $@

$(BUILD_DIR)/test_simd: tests/test_simd.cpp $(LIB) $(SQLITE_LINK) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $(INCLUDES) $< $(LIB) $(SQLITE_LINK) $(LDFLAGS) -o $@

$(BUILD_DIR)/test_cache: tests/test_cache.cpp $(LIB) $(SQLITE_LINK) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $(INCLUDES) $< $(LIB) $(SQLITE_LINK) $(LDFLAGS) -o $@

$(BUILD_DIR)/test_hnsw: tests/test_hnsw.cpp $(LIB) $(SQLITE_LINK) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $(INCLUDES) $< $(LIB) $(SQLITE_LINK) $(LDFLAGS) -o $@

$(EXAMPLE): examples/basic_search.cpp $(LIB) $(SQLITE_LINK) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $(INCLUDES) $< $(LIB) $(SQLITE_LINK) $(LDFLAGS) -o $@

test: $(TESTS)
	@for t in $(TESTS); do echo "==> $$t"; $$t || exit 1; done

example: $(EXAMPLE)
	$(EXAMPLE)

clean:
	rm -rf $(BUILD_DIR) $(CORE_OBJS)
