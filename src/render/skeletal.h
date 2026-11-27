#pragma once
// Skeletal animation: decoder for the Sony Edge animation files used by Spark2
// (`60AE` .anim_v2 / `60SE` .skel_v2), animation-tree evaluation and skinning palettes.
//
// The binary layout was reverse engineered from the iOS binary; see the comments in
// skeletal.cpp.  Lua talks to this module through the __Edge_* functions registered by
// Skeletal_Register(); the renderer fetches per-entity skinning matrices through
// Skeletal_GetPalette().
#include <string>
#include <vector>
#include <cstdint>

struct lua_State;

struct JointTRS {
    float q[4];   // rotation quaternion (x, y, z, w)
    float t[3];   // translation
    float s[3];   // scale
};

struct EdgeSkeleton {
    std::string name;
    int num_joints = 0;
    int num_channels = 0;
    std::vector<int> parent;            // -1 for the root
    std::vector<JointTRS> base;         // bind (reference) pose, local space
    std::vector<uint32_t> name_hashes;  // ~crc32(joint name)
    std::vector<float> base_model;      // num_joints * 16, column-major
    std::vector<float> inv_bind;        // num_joints * 16, column-major
};

struct EdgeAnim {
    std::string name;
    std::vector<uint8_t> data;          // file contents + zero padding
    float duration = 0.0f;
    float fps = 30.0f;
    int num_joints = 0;
    int num_frames = 0;
};

const EdgeSkeleton* Skeletal_GetSkeleton(const std::string& name);
const EdgeAnim* Skeletal_GetAnim(const std::string& name);

// Samples `anim` at `time` seconds into `pose` (which starts as the skeleton's bind pose).
// Returns false when the animation does not fit the skeleton.
bool Skeletal_Sample(const EdgeAnim& anim, const EdgeSkeleton& skel, float time, std::vector<JointTRS>& pose);

// Developer aid: checks every animation under `data_dir` against the skeleton it belongs to (prints the problems).
int Skeletal_ScanAll(const std::string& data_dir);

void Skeletal_Register(lua_State* L);
void Skeletal_Shutdown();

// Skinning matrices (num_joints * 16 floats, column-major) of an entity's animation
// instance, or nullptr when the id is unknown.
const float* Skeletal_GetPalette(int instance_id, int& out_count);
bool Skeletal_IsAwaitingFirstPose(int instance_id);

// The skeleton an instance animates (nullptr when the id is unknown).
const EdgeSkeleton* Skeletal_GetInstanceSkeleton(int instance_id);
int Skeletal_FindJointByName(int instance_id, const char* name);                    // -1 if there is none
bool Skeletal_GetJointModelPos(int instance_id, int joint, float out[3]);           // the joint's position in model space (the pose evaluated last)
// A skinned mesh that was made `t` away from its skeleton's rest pose (the giant snake of the dungeon: its mesh lies about 19 m beside the joints):
// the inverse bind of every joint then includes that offset.  Applies at once and to every later pose of the instance.
void Skeletal_SetBindOffset(int instance_id, const float t[3]);
