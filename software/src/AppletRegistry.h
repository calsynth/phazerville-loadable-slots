/*
 * Applet registries.
 *
 * Phase 1 of the loadable-slots project: the former compile-time template
 * Registry (variadic DeclareApplet<...> list, constexpr factory array) has
 * been replaced by a runtime registry of descriptors. Built-in applets are
 * registered at startup from a descriptor table; later, flash slots will
 * register their descriptors through the same interface.
 */
#pragma once

using RegID = uint64_t;

// A descriptor fully describes one applet to the registry: identity,
// UI metadata, and a factory that heap-allocates an instance.
template <class T>
struct AppletDescriptor {
    RegID id;
    uint8_t categories;
    const char* name;
    const uint8_t* icon;
    T* (*factory)();
};

// Produce a descriptor for an applet class declared with the static
// name/icon boilerplate (applet_name_ / applet_icon_).
// Factories allocate in RAM2 first (keeping OC::CORE::RAM2_HEADROOM free),
// falling back to PSRAM, and zero the block (upstream 5e1e9ce4).
#define OC_REGISTRY_ALLOC(T) \
  ([]() -> void* { \
    void* block = (OC::CORE::FreeRam() > OC::CORE::RAM2_HEADROOM) \
                    ? calloc(1, sizeof(T)) : nullptr; \
    if (!block) block = extmem_calloc(1, sizeof(T)); \
    return block; \
  })()

#define DECLARE_APPLET(T, Id, Categories) \
  AppletDescriptor<HemisphereApplet>{ Id, Categories, T::applet_name_(), \
    T::applet_icon_(), +[]() -> HemisphereApplet* { \
      void* block = OC_REGISTRY_ALLOC(T); \
      return block ? new (block) T() : nullptr; } }

// Audio applets identify themselves by name hash (see applet_id()).
// NOTE: no applet_icon_ reference — not all audio applets declare an icon
// (the base-class default is used), and the audio UI takes names/icons from
// instances, never from the registry.
#define DECLARE_AUDIO_APPLET(T) \
  AppletDescriptor<HemisphereAudioApplet>{ strhash(T::applet_name_()), 0, \
    T::applet_name_(), ZAP_ICON, \
    +[]() -> HemisphereAudioApplet* { \
      void* block = OC_REGISTRY_ALLOC(T); \
      return block ? new (block) T() : nullptr; } }

// Runtime registry: a bounded table of descriptors plus lazily created
// instances, one per (instance-slot, applet) pair.
// - MaxCount is the capacity of the descriptor table
// - Slots is the number of live instance positions (e.g. 4 quadrants)
template <class T, size_t MaxCount, size_t Slots>
class RuntimeRegistry {
public:
    using Descriptor = AppletDescriptor<T>;

    // Registries live in OCRAM (DMAMEM) to keep DTCM free for the stack.
    // DMAMEM is NOT zero-initialized by the Teensy 4 startup code, so Reset()
    // must be called before the first Register() (the registrars in the
    // _config.h files do this).
    void Reset() {
        count_ = 0;
        for (size_t s = 0; s < Slots; ++s)
            for (size_t i = 0; i < MaxCount; ++i)
                instances_[s][i] = nullptr;
    }

    size_t count() const { return count_; }

    // Returns false if the table is full or the ID is already taken by an
    // ACTIVE entry. A deactivated row with the same ID (its slot was erased)
    // is revived in place — its index is preserved, so an erase-then-reload
    // of the same app works without a reboot.
    bool Register(const Descriptor& d) {
        const int existing = Find(d.id);
        if (existing >= 0) {
            if (descriptors_[existing].factory) return false; // live duplicate
            descriptors_[existing] = d;                       // revive
            return true;
        }
        if (count_ >= MaxCount) return false;
        descriptors_[count_++] = d;
        return true;
    }

    // Active = present and instantiable (not a deactivated/erased row).
    bool IsActive(size_t idx) const {
        return idx < count_ && descriptors_[idx].factory != nullptr;
    }

    bool RegisterAll(const Descriptor* table, size_t n) {
        bool ok = true;
        for (size_t i = 0; i < n; ++i) ok = Register(table[i]) && ok;
        return ok;
    }

    // Index of an ID in the table, or -1 if unknown
    int Find(RegID id) const {
        for (size_t i = 0; i < count_; ++i)
            if (descriptors_[i].id == id) return (int)i;
        return -1;
    }

    RegID getId(size_t index) const { return descriptors_[index].id; }
    uint8_t getCategories(size_t index) const { return descriptors_[index].categories; }
    const char* getName(size_t index) const { return descriptors_[index].name; }
    const uint8_t* getIcon(size_t index) const { return descriptors_[index].icon; }

    T* get(RegID id, size_t slot = 0) const {
        int idx = Find(id);
        return (idx < 0) ? nullptr : get_by_index((size_t)idx, slot);
    }

    // True if any lane holds a live instance of this descriptor.
    bool HasInstances(size_t idx) const {
        if (idx >= count_) return false;
        for (size_t s = 0; s < Slots; ++s)
            if (instances_[s][idx]) return true;
        return false;
    }

    // Forget all instances of a descriptor without destroying them (the
    // memory leaks until reboot — the erase path uses this after evicting
    // every active use, so nothing calls into the stale code again).
    void DropInstances(size_t idx) {
        if (idx >= count_) return;
        for (size_t s = 0; s < Slots; ++s) instances_[s][idx] = nullptr;
    }

    // Make a descriptor un-instantiable (slot erased). The row stays so
    // indices don't shift; name marks it for the UI until reboot.
    void Deactivate(size_t idx, const char* tombstone) {
        if (idx >= count_) return;
        descriptors_[idx].factory = nullptr;
        if (tombstone) descriptors_[idx].name = tombstone;
    }

    T* get_by_index(size_t idx, size_t slot = 0) const {
        if (idx >= count_ || slot >= Slots) return nullptr;
        if (!descriptors_[idx].factory) return nullptr; // deactivated (erased slot)
        if (!instances_[slot][idx]) {
            Serial.printf("Free RAM: %d\n", OC::CORE::FreeRam());
            Serial.printf("AppletRegistry: new - ID: %u Index: %u Slot: %u\n",
                          (unsigned)descriptors_[idx].id, (unsigned)idx, (unsigned)slot);
            instances_[slot][idx] = descriptors_[idx].factory();
            if (instances_[slot][idx])
                Serial.println(instances_[slot][idx]->applet_name());
            // else: allocation failed (RAM2 and PSRAM exhausted)
        }
        return instances_[slot][idx];
    }

private:
    Descriptor descriptors_[MaxCount] = {};
    mutable T* instances_[Slots][MaxCount] = {};
    size_t count_ = 0;
};
