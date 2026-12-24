#include "Core/Foundation/types.h"
#include "Core/Foundation/context.h"

#include "Core/Tools/AssetBuilder/model_importer.h"
#include "Core/Tools/AssetBuilder/texture_importer.h"

#include "Core/Vendor/D3D12/d3d12.h"
#include <dxgidebug.h>
#include <dxgi1_6.h>
#include <wrl.h>

static AllocHeap g_InitHeap;

static DONT_IGNORE_RETURN bool
build_texture(AllocHeap texture_allocator, ID3D12Device* device, const char* texture_path, const char* project_root)
{
  if (texture_path[0] == 0)
  {
    return false;
  }

  ImportedTexture imported_texture;
  bool res = import_texture(texture_allocator, texture_path, project_root, &imported_texture);
  if (!res)
  {
    printf("Failed to import texture! Skipping...\n");
    return false;
  }

  res = write_texture_to_asset(device, project_root, imported_texture);
  if (!res)
  {
    printf("Failed to write texture to asset!\n");
    return false;
  }

  return true;
}

static DONT_IGNORE_RETURN bool
build_texture(const char* texture_path, const char* project_root)
{
  size_t kTextureAllocatorCommitSize  = MiB(512);
  size_t kTextureAllocatorReserveSize = GiB(8);
  LinearAllocator texture_allocator = init_linear_allocator(kTextureAllocatorCommitSize, kTextureAllocatorReserveSize);
  defer { destroy_linear_allocator(&texture_allocator); };

  ID3D12Device* device = nullptr;
  HASSERT(D3D12CreateDevice(nullptr, D3D_FEATURE_LEVEL_12_0, IID_PPV_ARGS(&device)));

  defer { COM_RELEASE(device); };

  return build_texture(texture_allocator, device, texture_path, project_root);
}

static DONT_IGNORE_RETURN bool
build_model(const char* model_path, const char* project_root)
{
  asset_builder::ImportedModel     imported_model;

  asset_builder::ImportedMaterial* imported_materials      = nullptr;
  u32                              imported_material_count = 0;

  bool res = asset_builder::import_model(
    g_InitHeap,
    model_path,
    project_root,
    &imported_model,
    &imported_materials,
    &imported_material_count
  );

  if (!res)
  {
    printf("Failed to import model!\n");
    return false;
  }

  res = asset_builder::write_model_to_asset(project_root, imported_model);
  if (!res)
  {
    printf("Failed to write model to asset!\n");
    return false;
  }

  asset_builder::free_imported_model(&imported_model);

  for (u32 imaterial = 0; imaterial < imported_material_count; imaterial++)
  {
    const asset_builder::ImportedMaterial* mat = imported_materials + imaterial;
    res = asset_builder::write_material_to_asset(project_root, *mat);
    if (!res)
    {
      printf("Failed to write material to asset!\n");
      return false;
    }
  }

  size_t kTextureAllocatorCommitSize  = MiB(512);
  size_t kTextureAllocatorReserveSize = GiB(8);
  LinearAllocator texture_allocator = init_linear_allocator(kTextureAllocatorCommitSize, kTextureAllocatorReserveSize);
  defer { destroy_linear_allocator(&texture_allocator); };

  ID3D12Device* device = nullptr;
  HASSERT(D3D12CreateDevice(nullptr, D3D_FEATURE_LEVEL_12_0, IID_PPV_ARGS(&device)));

  defer { COM_RELEASE(device); };

  for (u32 imaterial = 0; imaterial < imported_material_count; imaterial++)
  {
    const asset_builder::ImportedMaterial* mat = imported_materials + imaterial;
    for (u32 itexture = 0; itexture < mat->num_textures; itexture++)
    {
      defer { reset_linear_allocator(&texture_allocator); };

      const char* texture_path = mat->texture_paths[itexture];
      if (texture_path[0] == 0)
      {
        printf("Skipping empty texture slot!\n");
        continue;
      }

      res = build_texture(texture_allocator, device, texture_path, project_root);
      if (!res)
      {
        printf("Failed to build texture %s\n", texture_path);
      }
    }
  }

  return true;
}


// AssetBuilder.exe -<type> <input_path> <project_root_dir>
int main(int argc, const char** argv)
{
  static constexpr size_t kInitHeapSize = MiB(128);

  if (argc != 4)
  {
    printf("Invalid arguments!\n");
    printf("AssetBuilder.exe -<type> <input_path> <project_root>\n");
    return 1;
  }

  argv++;
  argc--;

  const char* type         = argv[0];
  const char* input_path   = argv[1];
  const char* project_root = argv[2];

  u8* init_memory                = HEAP_ALLOC(u8, GLOBAL_HEAP, kInitHeapSize);
  LinearAllocator init_allocator = init_linear_allocator(init_memory, kInitHeapSize);

  g_InitHeap                     = init_allocator;

  init_thread_context();

  bool res = true;
  if (_stricmp(type, "-model") == 0)
  {
    res = build_model(input_path, project_root);
  }
  else if (_stricmp(type, "-texture") == 0)
  {
    res = build_texture(input_path, project_root);
  }
  else
  {
    printf("Unknown asset type: %s. Valid asset types are model, texture.\n", type + 1);
    return 1;
  }

  if (!res)
  {
    printf("Asset builder failed!\n");
    return 1;
  }


  printf("\n\n=======================\nSuccessfully built asset!\n\n");

  SetConsoleOutputCP(CP_UTF8);
  setvbuf(stdout, nullptr, _IOFBF, 1000);


  const char* kLoml = "       へ   ♡   ╱|、    \n"
                      "    ૮ - ՛)     (` - 7   \n"
                      "    / ⁻ ៸|     |、⁻〵     \n"
                      "乀 (ˍ, ل ل     じしˍ,)ノ \n\n";

  printf(kLoml);


  return 0;
}

