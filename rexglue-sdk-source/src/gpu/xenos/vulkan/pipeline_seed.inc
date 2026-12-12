#if defined(__ANDROID__)
  // Optional APK seed. Keep the writable title cache independent of APK updates.
  if (const char* seed_root = std::getenv("NFS_SHADER_SEED");
      seed_root && *seed_root && !edram_fragment_shader_interlock) {
    auto load_seed = [&]() -> bool {
      const std::filesystem::path directory(seed_root);
      std::ifstream xsh(directory / shader_storage_file_path.filename(),
                        std::ios::binary | std::ios::ate);
      std::ifstream xpso(directory / pipeline_storage_file_path.filename(), std::ios::binary);
      const std::streamoff shader_bytes = xsh.tellg();
      xsh.seekg(0);
      auto read_record = [](std::ifstream& input, auto& record) {
        return bool(input.read(reinterpret_cast<char*>(&record), sizeof(record)));
      };
      decltype(shader_storage_file_header) sh{};
      decltype(pipeline_storage_file_header) ph{};
      if (shader_bytes < std::streamoff(sizeof(sh)) || !read_record(xsh, sh) ||
          sh.magic != shader_storage_magic || sh.version != ShaderStoredHeader::kVersion ||
          !read_record(xpso, ph) || ph.magic != pipeline_storage_magic ||
          ph.magic_api != pipeline_storage_magic_api || ph.version != pipeline_storage_version) {
        return false;
      }

      // Check the whole pair before exposing any new entries to the renderer.
      std::set<u64> known_pipelines;
      for (const auto& stored : pipeline_stored_descriptions) {
        known_pipelines.insert(stored.description_hash);
      }
      std::vector<PipelineStoredDescription> additions;
      while (xpso.peek() != std::char_traits<char>::eof()) {
        PipelineStoredDescription stored{};
        if (!read_record(xpso, stored) || stored.description.GetHash() != stored.description_hash) {
          return false;
        }
        if (known_pipelines.insert(stored.description_hash).second &&
            IsPipelineSupported(stored.description)) {
          additions.push_back(stored);
        }
      }
      if (xpso.bad()) return false;

      std::vector<std::pair<ShaderStoredHeader, std::vector<u32>>> new_shaders;
      size_t remaining = size_t(shader_bytes) - sizeof(sh);
      while (remaining) {
        ShaderStoredHeader header{};
        if (remaining < sizeof(header) || !read_record(xsh, header)) return false;
        remaining -= sizeof(header);
        const size_t count = header.ucode_dword_count;
        if (!count || count > remaining / sizeof(u32)) return false;
        const size_t bytes = count * sizeof(u32);
        std::vector<u32> words(count);
        if (!xsh.read(reinterpret_cast<char*>(words.data()), std::streamsize(bytes)) ||
            XXH3_64bits(words.data(), bytes) != header.ucode_data_hash) {
          return false;
        }
        remaining -= bytes;
        if (!shaders_.contains(header.ucode_data_hash)) {
          new_shaders.emplace_back(header, std::move(words));
        }
      }

      const size_t shader_count = shaders_.size();
      const size_t pipeline_count = pipeline_stored_descriptions.size();
      for (const auto& [header, words] : new_shaders) {
        // LoadShader deduplicates by hash. Leave storage indices alone so a
        // new runtime pipeline can still save its own shader dependencies.
        LoadShader(header.type, words.data(), header.ucode_dword_count, header.ucode_data_hash);
      }
      auto has_stage = [&](u64 hash, xenos::ShaderType type) {
        const auto it = shaders_.find(hash);
        return it != shaders_.end() && it->second->GetType() == type;
      };
      for (const auto& stored : additions) {
        const auto& desc = stored.description;
        if (!has_stage(desc.vertex_shader_hash, xenos::ShaderType::kVertex) ||
            (desc.pixel_shader_hash && !has_stage(desc.pixel_shader_hash, xenos::ShaderType::kPixel)) ||
            (!desc.pixel_shader_hash && desc.pixel_shader_modification)) {
          continue;
        }
        pipeline_stored_descriptions.push_back(stored);
        shader_translations_needed.emplace(desc.vertex_shader_hash, desc.vertex_shader_modification);
        if (desc.pixel_shader_hash) {
          shader_translations_needed.emplace(desc.pixel_shader_hash, desc.pixel_shader_modification);
        }
      }
      std::fprintf(stderr, "VK SEED shaders_added=%zu pipelines_added=%zu\n",
                   shaders_.size() - shader_count, pipeline_stored_descriptions.size() - pipeline_count);
      return true;
    };
    if (!load_seed()) std::fprintf(stderr, "VK SEED ignored invalid or incomplete pair\n");
  }
#endif
