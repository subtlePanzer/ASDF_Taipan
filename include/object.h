// -----------------------------------------------------------------------------
// ASDF 2027 'Taipan' language - (c) 2026 Riley Lorenz  & ASDF Robotics
// -----------------------------------------------------------------------------

#ifndef tp_object_h
#define tp_object_h

#include "common.h"
#include "chunk.h"
#include "hardware.h"
#include "value.h"

#define OBJ_TYPE(value)   (AS_OBJ(value)->type)

#define IS_CLOSURE(value)  is_obj_type(value, OBJ_CLOSURE)
#define IS_FUNCTION(value) is_obj_type(value, OBJ_FUNCTION)
#define IS_NATIVE(value)   is_obj_type(value, OBJ_NATIVE)
#define IS_STRING(value)   is_obj_type(value, OBJ_STRING)
#define IS_MGROUP(value)   is_obj_type(value, OBJ_VAL)
#define IS_MAP(value)      is_obj_type(value, OBJ_MAP)

#define AS_CLOSURE(value)  ((ObjClosure*)AS_OBJ(value))
#define AS_FUNCTION(value) ((ObjFunction*)AS_OBJ(value))
#define AS_NATIVE(value)   (((ObjNative*)AS_OBJ(value)))->function;
#define AS_STRING(value)   ((ObjString*)AS_OBJ(value))
#define AS_CSTRING(value)  (((ObjString*)AS_OBJ(value))->chars)
#define AS_MGROUP(value)   ((ObjMGroup*)AS_OBJ(value))
#define AS_MAP(value)      ((ObjMap*)AS_OBJ(value))

typedef enum {
        OBJ_CLOSURE,
        OBJ_FUNCTION,
        OBJ_NATIVE,
        OBJ_STRING,
        OBJ_UPVALUE,
        OBJ_MGROUP,
        OBJ_MAP,
} ObjType;

struct Obj {
        ObjType type;
        bool is_marked;
        struct Obj* next;
};

typedef struct {
        Obj obj;
        int arity;
        int upvalue_count;
        Chunk chunk;
        ObjString* name;
} ObjFunction;

typedef Value(*NativeFn)(int argc, Value* args);

typedef struct {
        Obj obj;
        NativeFn function;
} ObjNative;

struct ObjString {
        Obj obj;
        int length;
        char* chars;
        uint32_t hash;
};

typedef struct {
        Value key;
        Value value;
} MapEntry;

typedef struct ObjUpvalue {
        Obj obj;
        Value* location;
        Value closed;
        struct ObjUpvalue* next;
} ObjUpvalue;

typedef struct {
        Obj obj;
        ObjFunction* function;
        ObjUpvalue** upvalues;
        int upvalue_count;
} ObjClosure;

typedef struct {
        Obj obj;
        int count;
        int capacity;
        MapEntry* entries;
} ObjMap;

typedef struct {
        Obj obj;
        int motorc;
        char* name;
        int8_t* motors;
} ObjMGroup;

ObjClosure* new_closure(ObjFunction* function);
ObjFunction* new_function();
ObjNative* new_native(NativeFn function);
ObjMGroup* new_mgroup(motor_group m);

ObjMap* new_map();
bool map_get(ObjMap* map, Value key, Value* out);
void map_set(ObjMap* map, Value key, Value value);
bool free_map(ObjMap* map);

ObjString* take_string(char* chars, int length);
ObjString* copy_string(const char* chars, int len);
ObjUpvalue* new_upvalue(Value* slot);

const char* stringify_object(Value value);
void print_object(Value value);

static inline bool is_obj_type(Value value, ObjType type) {
        return IS_OBJ(value) && AS_OBJ(value)->type == type;
}

#endif // tp_object_h
