// -----------------------------------------------------------------------------
// ASDF 2027 'Taipan' language - (c) 2026 Riley Lorenz  & ASDF Robotics
// -----------------------------------------------------------------------------

#include <stdio.h>
#include <string.h>

#include "hardware.h"
#include "memory.h"
#include "object.h"
#include "table.h"
#include "value.h"
#include "vm.h"

#define OBJMAP_MAX_LOAD 0.75

#define ALLOCATE_OBJ(type, object_type) \
        (type*)allocate_obj(sizeof(type), object_type)

static Obj* allocate_obj(size_t size, ObjType type) {
        Obj* object = (Obj*)reallocate(NULL, 0, size);
        object->type = type;
        object->is_marked = false;

        object->next = vm.objects;
        vm.objects = object;

#ifdef DEBUG_LOG_GC
        printf("%p allocate %zu for %d\n", (void*)object, size, type);
#endif

        return object;
}

uint32_t hash_value(Value value) {
        if (IS_BOOL(value)) return AS_BOOL(value) ? 3 : 5;
        if (IS_NIL(value)) return 7;
        if (IS_NUMBER(value)) {
                double num = AS_NUMBER(value);
                uint32_t* bytes = (uint32_t*)&num;
                return bytes[0] ^ bytes[1];
        }
        if (IS_PORT(value)) {
                double num = value.as.port;
                uint32_t* bytes = (uint32_t*)&num;
                return bytes[0] ^ bytes[1];
        }
        if (IS_MG(value)) return 9; // TODO: all MGs are equal
        if (IS_STRING(value)) {
                return AS_STRING(value)->hash;
        }
        return (uint32_t)(uintptr_t)AS_OBJ(value);
}

static MapEntry* find_entry(MapEntry* entries, int capacity, Value key) {
        uint32_t hash = hash_value(key);
        uint32_t index = hash & (capacity - 1);

        for (;;) {
                MapEntry* entry = &entries[index];

                if (IS_NIL(entry->key)) {
                        if (IS_NIL(entry->value))
                                return entry;
                } else if (values_eq(entry->key, key)) {
                        return entry;
                }

                index = (index + 1) & (capacity - 1);
        }
}

ObjMap* new_map() {
        ObjMap* map = ALLOCATE_OBJ(ObjMap, OBJ_MAP);
        map->count = 0;
        map->capacity = 0;
        map->entries = NULL;
        return map;
}

bool map_get(ObjMap* map, Value key, Value* out) {
        if (map->count == 0) return false;

        MapEntry* entry = find_entry(map->entries, map->capacity, key);
        if (IS_NIL(entry->key)) return false;

        *out = entry->value;
        return true;
}

static void adj_capacity(ObjMap* map, int capacity) {
        MapEntry* entries = ALLOCATE(MapEntry, capacity);
        for (int i = 0; i < capacity; i++) {
                entries[i].key = NIL_VAL;
                entries[i].value = NIL_VAL;
        }

        map->count = 0;
        for (int i = 0; i < map->capacity; i++) {
                MapEntry* old_entry = &map->entries[i];
                if (IS_NIL(old_entry->key)) continue;

                MapEntry* dest = find_entry(entries, capacity, old_entry->key);
                dest->key = old_entry->key;
                dest->value = old_entry->value;
                map->count++;
        }

        FREE_ARRAY(MapEntry, map->entries, map->capacity);
        map->entries = entries;
        map->capacity = capacity;
}

void map_set(ObjMap* map, Value key, Value value) {
        if (map->count + 1 > map->capacity * OBJMAP_MAX_LOAD) {
                int capacity = map->capacity < 8 ? 8 : map->capacity * 2;
                adj_capacity(map, capacity);
        }

        MapEntry* entry = find_entry(map->entries, map->capacity, key);
        bool is_new_key = IS_NIL(entry->key);

        if (is_new_key && IS_NIL(entry->value)) {
                map->count++;
        }

        entry->key = key;
        entry->value = value;
}

bool free_map(ObjMap* map) {

}

ObjClosure* new_closure(ObjFunction* function) {
        ObjUpvalue** upvalues = ALLOCATE(ObjUpvalue*,
                function->upvalue_count);
        for (int i = 0; i < function->upvalue_count; i++)
                upvalues[i] = NULL;


        ObjClosure* closure = ALLOCATE_OBJ(ObjClosure, OBJ_CLOSURE);
        closure->function = function;
        closure->upvalues = upvalues;
        closure->upvalue_count = function->upvalue_count;
        return closure;
}

ObjFunction* new_function() {
        ObjFunction* function = ALLOCATE_OBJ(ObjFunction, OBJ_FUNCTION);
        function->arity = 0;
        function->upvalue_count = 0;
        function->name = NULL;
        init_chunk(&function->chunk);
        return function;
}

ObjNative* new_native(NativeFn function) {
        ObjNative* native = ALLOCATE_OBJ(ObjNative, OBJ_NATIVE);
        native->function = function;
        return native;
}

ObjMGroup* new_mgroup(motor_group m) {
        ObjMGroup* group = ALLOCATE_OBJ(ObjMGroup, OBJ_MGROUP);
        group->motors = m.motors;
        group->motorc = m.mcount;
        group->name = NULL;
        return group;
}

static ObjString* allocate_string(char* chars, int len, uint32_t hash) {
        ObjString* string = ALLOCATE_OBJ(ObjString, OBJ_STRING);
        string->length = len;
        string->chars = chars;
        string->hash = hash;

        push(OBJ_VAL(string));
        table_set(&vm.strings, string, NIL_VAL);
        pop();

        return string;
}

__attribute__((always_inline)) inline
__attribute__((pure))
static uint32_t hash_string(const char* key, int len) {
        uint32_t hash = 216613626U;

        const uint8_t* p = (const uint8_t*)key;
        const uint8_t* end = p + len;

        while (p < end) {
                hash ^= *p++;
                hash *= 16777619;
        }

        return hash;
}

ObjString* take_string(char* chars, int len) {
        uint32_t hash = hash_string(chars, len);
        ObjString* interned = table_find_string(&vm.strings, chars, len, hash);

        if (interned != NULL) {
                FREE_ARRAY(char, chars, len + 1);
                return interned;
        }

        return allocate_string(chars, len, hash);
}

ObjString* copy_string(const char* chars, int len) {
        uint32_t hash = hash_string(chars, len);
        ObjString* interned = table_find_string(&vm.strings, chars, len, hash);

        if (interned != NULL) return interned;

        char* heap_chars = ALLOCATE(char, len + 1);
        memcpy(heap_chars, chars, len);
        heap_chars[len] = '\0';
        return allocate_string(heap_chars, len, hash);
}

ObjUpvalue* new_upvalue(Value* slot) {
        ObjUpvalue* upvalue = ALLOCATE_OBJ(ObjUpvalue, OBJ_UPVALUE);
        upvalue->closed = NIL_VAL;
        upvalue->location = slot;
        upvalue->next = NULL;
        return upvalue;
}

static const char* stringify_function(ObjFunction* function) {
        if (function->name == NULL)
                return ("<script>");

        return ("<fn %s>", function->name->chars);
}

const char* stringify_object(Value value) {
        switch (OBJ_TYPE(value)) {
                case OBJ_CLOSURE:
                        return stringify_function(AS_CLOSURE(value)->function);
                case OBJ_FUNCTION:
                        return stringify_function(AS_FUNCTION(value));
                case OBJ_NATIVE:
                        return "<native fn>";
                case OBJ_STRING:
                        return AS_CSTRING(value);
                case OBJ_UPVALUE:
                        return "<upvalue>";
                case OBJ_MGROUP:
                        return "<motorgroup>";
                case OBJ_MAP:
                        return "<map>";
        }
}

void print_object(Value value) {
        printf(stringify_object(value));
}
