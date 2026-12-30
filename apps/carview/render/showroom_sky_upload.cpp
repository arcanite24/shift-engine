#include "render/xb1_sky_pass.h"
#include "showroom_internal.h"

#include "sky_frag_spv.h"
#include "sky_vert_spv.h"
#include "stars_frag_spv.h"
#include "stars_vert_spv.h"

#include <algorithm>

namespace carview {

namespace {

VkResult create_sky_shader_module(VkDevice device, const uint32_t* code, size_t bytes, VkShaderModule& mod) {
  VkShaderModuleCreateInfo ci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
  ci.codeSize = bytes;
  ci.pCode = code;
  return vkCreateShaderModule(device, &ci, nullptr, &mod);
}

struct SkyShaderBundle {
  VkShaderModule sv = VK_NULL_HANDLE;
  VkShaderModule sf = VK_NULL_HANDLE;
  VkShaderModule stv = VK_NULL_HANDLE;
  VkShaderModule stf = VK_NULL_HANDLE;
};

void destroy_sky_shaders(VkDevice device, SkyShaderBundle& s) {
  if (s.sv) vkDestroyShaderModule(device, s.sv, nullptr);
  if (s.sf) vkDestroyShaderModule(device, s.sf, nullptr);
  if (s.stv) vkDestroyShaderModule(device, s.stv, nullptr);
  if (s.stf) vkDestroyShaderModule(device, s.stf, nullptr);
  s = {};
}

bool create_sky_shaders(VkDevice device, SkyShaderBundle& s, std::string& error) {
  if (create_sky_shader_module(device, kSky_vert_spv, sizeof(kSky_vert_spv), s.sv) != VK_SUCCESS ||
      create_sky_shader_module(device, kSky_frag_spv, sizeof(kSky_frag_spv), s.sf) != VK_SUCCESS ||
      create_sky_shader_module(device, kStars_vert_spv, sizeof(kStars_vert_spv), s.stv) != VK_SUCCESS ||
      create_sky_shader_module(device, kStars_frag_spv, sizeof(kStars_frag_spv), s.stf) != VK_SUCCESS) {
    destroy_sky_shaders(device, s);
    error = "sky shader modules";
    return false;
  }
  return true;
}

void write_sky_descriptor_sets(VkDevice device, VkSampler sky_samp, VkBuffer ubo_buf, VkDeviceSize ubo_size,
                               VkDescriptorSet sets[6], const VkImageView disc_views[6],
                               const VkImageView shared_views[10], VkImageView xb1_lut_view, VkBuffer xb1_ubo_buf,
                               VkDeviceSize xb1_ubo_size) {
  for (int disc = 0; disc < 6; ++disc) {
    VkDescriptorBufferInfo buf{ubo_buf, 0, ubo_size};
    VkDescriptorBufferInfo xb1_buf{xb1_ubo_buf, 0, xb1_ubo_size};
    VkImageView views[12];
    views[0] = disc_views[disc];
    for (int i = 0; i < 10; ++i) views[i + 1] = shared_views[i];
    views[11] = xb1_lut_view;
    VkDescriptorImageInfo imgs[12];
    VkWriteDescriptorSet writes[14]{};
    writes[0] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    writes[0].dstSet = sets[disc];
    writes[0].dstBinding = 0;
    writes[0].descriptorCount = 1;
    writes[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC;
    writes[0].pBufferInfo = &buf;
    for (uint32_t b = 0; b < 12; ++b) {
      imgs[b] = {sky_samp, views[b], VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
      writes[b + 1] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
      writes[b + 1].dstSet = sets[disc];
      writes[b + 1].dstBinding = b + 1;
      writes[b + 1].descriptorCount = 1;
      writes[b + 1].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
      writes[b + 1].pImageInfo = &imgs[b];
    }
    writes[13] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    writes[13].dstSet = sets[disc];
    writes[13].dstBinding = 13;
    writes[13].descriptorCount = 1;
    writes[13].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    writes[13].pBufferInfo = &xb1_buf;
    vkUpdateDescriptorSets(device, 14, writes, 0, nullptr);
  }
}

struct SkyPipelineTargets {
  VkPipeline* base = nullptr;
  VkPipeline* layers = nullptr;
  VkPipeline* stars = nullptr;
  VkPipeline* env_base = nullptr;
  VkPipeline* env_layers = nullptr;
};

VkResult create_env_sky_pipelines(VkDevice device, VkPipelineCache cache, VkFormat hdr_fmt,
                                  const VkPipelineRenderingCreateInfo& rend, const VkGraphicsPipelineCreateInfo& gp,
                                  const VkPipelineDynamicStateCreateInfo& dyn,
                                  const VkPipelineColorBlendAttachmentState& blend_att, VkPipeline* env_base,
                                  VkPipeline* env_layers) {
  VkPipelineRenderingCreateInfo env_rend = rend;
  env_rend.pColorAttachmentFormats = &hdr_fmt;
  VkPipelineMultisampleStateCreateInfo ms1{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
  ms1.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
  VkGraphicsPipelineCreateInfo egp = gp;
  egp.pNext = &env_rend;
  egp.pMultisampleState = &ms1;
  egp.pDynamicState = &dyn;
  VkPipelineColorBlendAttachmentState eatt{};
  eatt.colorWriteMask = blend_att.colorWriteMask;
  VkPipelineColorBlendStateCreateInfo ecb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
  ecb.attachmentCount = 1;
  ecb.pAttachments = &eatt;
  egp.pColorBlendState = &ecb;
  VkResult res = vkCreateGraphicsPipelines(device, cache, 1, &egp, nullptr, env_base);
  if (res == VK_SUCCESS) {
    eatt = blend_att;
    res = vkCreateGraphicsPipelines(device, cache, 1, &egp, nullptr, env_layers);
  }
  return res;
}

VkResult build_sky_pipelines(VkDevice device, VkPipelineCache cache, VkFormat scene_fmt, VkFormat depth_fmt,
                             VkFormat hdr_fmt, VkSampleCountFlagBits samples, bool post_linear, bool reverse_z,
                             bool vrs_supported, VkPipelineLayout sky_layout, VkPipelineLayout stars_layout,
                             const SkyShaderBundle& sh, const SkyPipelineTargets& out) {
  const VkBool32 frag_spec_data[2] = {
      post_linear ? VK_TRUE : VK_FALSE,
#ifdef __ANDROID__
      VK_TRUE,
#else
      VK_FALSE,
#endif
  };
  const VkBool32 rev_z = reverse_z ? VK_TRUE : VK_FALSE;
  const VkSpecializationMapEntry spec_frag_entries[2] = {
      {0, 0, sizeof(VkBool32)},
      {2, sizeof(VkBool32), sizeof(VkBool32)},
  };
  const VkSpecializationInfo spec_frag{2, spec_frag_entries, sizeof(frag_spec_data), frag_spec_data};
  const VkSpecializationMapEntry spec_rev{1, 0, sizeof(VkBool32)};
  const VkSpecializationInfo spec_vert{1, &spec_rev, sizeof(VkBool32), &rev_z};

  VkPipelineRenderingCreateInfo rend{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
  rend.colorAttachmentCount = 1;
  rend.pColorAttachmentFormats = &scene_fmt;
  rend.depthAttachmentFormat = depth_fmt;

  VkPipelineVertexInputStateCreateInfo empty_vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
  VkPipelineInputAssemblyStateCreateInfo tri_ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
  tri_ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
  VkPipelineViewportStateCreateInfo vp{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
  vp.viewportCount = vp.scissorCount = 1;
  VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
  rs.polygonMode = VK_POLYGON_MODE_FILL;
  rs.cullMode = VK_CULL_MODE_NONE;
  rs.lineWidth = 1.0f;
  VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
  ms.rasterizationSamples = samples;
  VkPipelineDepthStencilStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
  ds.depthTestEnable = VK_TRUE;
  ds.depthWriteEnable = VK_FALSE;
  ds.depthCompareOp = reverse_z ? VK_COMPARE_OP_GREATER_OR_EQUAL : VK_COMPARE_OP_LESS_OR_EQUAL;

  const VkDynamicState dyn_states[3] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR,
                                        VK_DYNAMIC_STATE_FRAGMENT_SHADING_RATE_KHR};
  VkPipelineDynamicStateCreateInfo dyn{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
  dyn.dynamicStateCount = 2;
  dyn.pDynamicStates = dyn_states;
  VkPipelineDynamicStateCreateInfo dyn_sky{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
  dyn_sky.dynamicStateCount = vrs_supported ? 3u : 2u;
  dyn_sky.pDynamicStates = dyn_states;

  const VkPipelineShaderStageCreateInfo sky_stages[2] = {{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr,
                                                          0, VK_SHADER_STAGE_VERTEX_BIT, sh.sv, "main", &spec_vert},
                                                         {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr,
                                                          0, VK_SHADER_STAGE_FRAGMENT_BIT, sh.sf, "main", &spec_frag}};

  VkPipelineColorBlendAttachmentState att{};
  att.colorWriteMask =
      VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
  VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
  cb.attachmentCount = 1;
  cb.pAttachments = &att;

  VkGraphicsPipelineCreateInfo gp{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
  gp.pNext = &rend;
  gp.stageCount = 2;
  gp.pStages = sky_stages;
  gp.pVertexInputState = &empty_vi;
  gp.pInputAssemblyState = &tri_ia;
  gp.pViewportState = &vp;
  gp.pRasterizationState = &rs;
  gp.pMultisampleState = &ms;
  gp.pDepthStencilState = &ds;
  gp.pColorBlendState = &cb;
  gp.pDynamicState = &dyn_sky;
  gp.layout = sky_layout;

  VkResult res = vkCreateGraphicsPipelines(device, cache, 1, &gp, nullptr, out.base);

  att.blendEnable = VK_TRUE;
  att.srcColorBlendFactor = VK_BLEND_FACTOR_ONE;
  att.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
  att.colorBlendOp = VK_BLEND_OP_ADD;
  att.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
  att.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
  att.alphaBlendOp = VK_BLEND_OP_ADD;
  if (res == VK_SUCCESS) res = vkCreateGraphicsPipelines(device, cache, 1, &gp, nullptr, out.layers);
  if (res == VK_SUCCESS && out.env_base && out.env_layers) {
    res = create_env_sky_pipelines(device, cache, hdr_fmt, rend, gp, dyn, att, out.env_base, out.env_layers);
  }

  // Starfield pipeline: instanced 6-vertex quads (portable across all Vulkan backends).
  VkVertexInputBindingDescription star_bind{0, 16, VK_VERTEX_INPUT_RATE_INSTANCE};
  VkVertexInputAttributeDescription star_attr{0, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 0};
  VkPipelineVertexInputStateCreateInfo star_vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
  star_vi.vertexBindingDescriptionCount = 1;
  star_vi.pVertexBindingDescriptions = &star_bind;
  star_vi.vertexAttributeDescriptionCount = 1;
  star_vi.pVertexAttributeDescriptions = &star_attr;
  const VkPipelineShaderStageCreateInfo star_stages[2] = {
      {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_VERTEX_BIT, sh.stv, "main",
       &spec_vert},
      {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_FRAGMENT_BIT, sh.stf, "main",
       &spec_frag}};
  gp.pStages = star_stages;
  gp.pVertexInputState = &star_vi;
  gp.pInputAssemblyState = &tri_ia;
  gp.pDynamicState = &dyn_sky;
  gp.layout = stars_layout;
  if (res == VK_SUCCESS) res = vkCreateGraphicsPipelines(device, cache, 1, &gp, nullptr, out.stars);
  return res;
}

bool create_sky_descriptor_pool_and_sets(VkDevice device, VkDescriptorSetLayout layout, VkDescriptorPool& pool,
                                         VkDescriptorSet sets[6]) {
  const VkDescriptorPoolSize psizes[3] = {{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 6},
                                          {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 6 * 12},
                                          {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 6}};
  VkDescriptorPoolCreateInfo pool_ci{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
  pool_ci.maxSets = 6;
  pool_ci.poolSizeCount = 3;
  pool_ci.pPoolSizes = psizes;
  if (vkCreateDescriptorPool(device, &pool_ci, nullptr, &pool) != VK_SUCCESS) return false;
  VkDescriptorSetLayout set_layouts[6];
  for (int i = 0; i < 6; ++i) set_layouts[i] = layout;
  VkDescriptorSetAllocateInfo alloc{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
  alloc.descriptorPool = pool;
  alloc.descriptorSetCount = 6;
  alloc.pSetLayouts = set_layouts;
  return vkAllocateDescriptorSets(device, &alloc, sets) == VK_SUCCESS;
}

}  // namespace

bool Showroom::upload_sky(const world::RealTimeSkyAssets& assets, std::string& error) {
  if (guest_ || !r_.device_) return true;
  if (sky_ready_) return true;

  auto upload_rgba = [&](const fh1::RgbaImage& img, GpuTexture& out, bool fallback_black) -> bool {
    bake::Texture tex;
    tex.format = bake::TextureFormat::kRgba8;
    if (img.width > 0 && img.height > 0 && img.rgba.size() == size_t(img.width) * img.height * 4) {
      tex.levels.push_back({img.width, img.height, img.rgba});
    } else {
      const uint8_t v = fallback_black ? 0 : 255;
      tex.levels.push_back({1, 1, {v, v, v, v}});
    }
    return upload_texture(&tex, false, out, error);
  };

  if (!upload_rgba(assets.sun, sky_sun_, true)) return false;
  for (int i = 0; i < 5; ++i) {
    if (!upload_rgba(assets.moons[size_t(i)], sky_moons_[i], true)) return false;
  }
  if (!upload_rgba(assets.dither, sky_dither_, false) || !upload_rgba(assets.far_cloud_front, sky_far_f_, true) ||
      !upload_rgba(assets.far_cloud_back, sky_far_b_, true) ||
      !upload_rgba(assets.far_cloud_mask, sky_far_mask_, false) ||
      !upload_rgba(assets.close_alpha_front, sky_close_ad_f_, true) ||
      !upload_rgba(assets.close_alpha_back, sky_close_ad_b_, true) ||
      !upload_rgba(assets.close_ambient_front, sky_close_am_f_, false) ||
      !upload_rgba(assets.close_ambient_back, sky_close_am_b_, false) ||
      !upload_rgba(assets.close_tb_front, sky_close_tb_f_, true) ||
      !upload_rgba(assets.close_tb_back, sky_close_tb_b_, true)) {
    return false;
  }
  sky_has_textures_ = assets.loaded();

  if (!assets.stars.empty()) {
    std::vector<float> star_data;
    star_data.reserve(assets.stars.size() * 4);
    for (const auto& s : assets.stars) {
      star_data.insert(star_data.end(), {s.x, s.y, s.z, s.brightness});
    }
    if (!r_.upload_buffer(star_data.data(), star_data.size() * sizeof(float), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                          star_vertices_)) {
      error = "starfield vertex buffer";
      return false;
    }
    star_count_ = uint32_t(assets.stars.size());
  }

  if (!create_ubo_ring(sky_ubo_, sizeof(SkyUniforms), Renderer::kFramesInFlight * 2u, error)) {
    error = "sky uniform buffer";
    return false;
  }

  VkDescriptorSetLayoutBinding bindings[14]{};
  bindings[0] = {0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
  for (uint32_t b = 1; b < 13; ++b)
    bindings[b] = {b, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
  bindings[13] = {13, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
  VkDescriptorSetLayoutCreateInfo set_ci{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
  set_ci.bindingCount = 14;
  set_ci.pBindings = bindings;
  VK_TRY(vkCreateDescriptorSetLayout(r_.device_, &set_ci, nullptr, &sky_set_layout_), "sky set layout");

  VkPipelineLayoutCreateInfo pl_ci{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
  pl_ci.setLayoutCount = 1;
  pl_ci.pSetLayouts = &sky_set_layout_;
  VK_TRY(vkCreatePipelineLayout(r_.device_, &pl_ci, nullptr, &sky_pipe_layout_), "sky pipeline layout");

  VkPushConstantRange star_pc{VK_SHADER_STAGE_VERTEX_BIT, 0, 96};
  VkPipelineLayoutCreateInfo spl_ci{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
  spl_ci.pushConstantRangeCount = 1;
  spl_ci.pPushConstantRanges = &star_pc;
  VK_TRY(vkCreatePipelineLayout(r_.device_, &spl_ci, nullptr, &stars_pipe_layout_), "stars pipeline layout");

  if (!create_sky_descriptor_pool_and_sets(r_.device_, sky_set_layout_, sky_pool_, sky_sets_)) {
    error = "sky descriptor pool/sets";
    return false;
  }

  const VkImageView disc_views[6] = {sky_sun_.view,      sky_moons_[0].view, sky_moons_[1].view,
                                     sky_moons_[2].view, sky_moons_[3].view, sky_moons_[4].view};
  const VkImageView shared_views[10] = {
      sky_dither_.view,     sky_far_f_.view,      sky_far_b_.view,      sky_far_mask_.view,   sky_close_ad_f_.view,
      sky_close_ad_b_.view, sky_close_am_f_.view, sky_close_am_b_.view, sky_close_tb_f_.view, sky_close_tb_b_.view};
  const VkSampler sky_samp = r_.sampler_ ? r_.sampler_ : sampler_;
  VkImageView xb1_lut_view = VK_NULL_HANDLE;
  VkBuffer xb1_ubo_buf = VK_NULL_HANDLE;
  VkDeviceSize xb1_ubo_size = 0u;
  if (!detail::ensure_xb1_sky_resources(this, r_.device_, r_.allocator_, r_.pipeline_cache(), sky_samp, xb1_lut_view,
                                        xb1_ubo_buf, xb1_ubo_size)) {
    error = "xb1 sky resources";
    return false;
  }
  write_sky_descriptor_sets(r_.device_, sky_samp, sky_ubo_.buf.buffer, sizeof(SkyUniforms), sky_sets_, disc_views,
                            shared_views, xb1_lut_view, xb1_ubo_buf, xb1_ubo_size);

  SkyShaderBundle sh;
  if (!create_sky_shaders(r_.device_, sh, error)) return false;
  SkyPipelineTargets targets{&sky_pipe_base_, &sky_pipe_layers_, &stars_pipe_,
                             dyn_env_ready_ ? &env_sky_pipe_base_ : nullptr,
                             dyn_env_ready_ ? &env_sky_pipe_layers_ : nullptr};
  const VkFormat env_fmt = low_memory_mode_ ? r_.bloom_format() : VK_FORMAT_R16G16B16A16_SFLOAT;
  const VkResult res = build_sky_pipelines(r_.device_, r_.pipeline_cache(), r_.scene_format(), r_.depth_format_,
                                           env_fmt, r_.samples_, r_.post(), r_.reverse_z(), r_.vrs_supported(),
                                           sky_pipe_layout_, stars_pipe_layout_, sh, targets);
  destroy_sky_shaders(r_.device_, sh);
  VK_TRY(res, "sky pipelines");

  if (dyn_env_ready_ && env_sky_ubo_.ready() &&
      create_sky_descriptor_pool_and_sets(r_.device_, sky_set_layout_, env_pool_, env_sky_sets_)) {
    write_sky_descriptor_sets(r_.device_, sky_samp, env_sky_ubo_.buf.buffer, sizeof(SkyUniforms), env_sky_sets_,
                              disc_views, shared_views, xb1_lut_view, xb1_ubo_buf, xb1_ubo_size);
  }
  sky_ready_ = true;
  return true;
}

bool Showroom::rebuild_sky_msaa_pipelines(std::string& error) {
  if (!sky_ready_ || !r_.device_ || !sky_pipe_layout_ || !stars_pipe_layout_) return true;
  if (sky_pipe_base_) {
    vkDestroyPipeline(r_.device_, sky_pipe_base_, nullptr);
    sky_pipe_base_ = VK_NULL_HANDLE;
  }
  if (sky_pipe_layers_) {
    vkDestroyPipeline(r_.device_, sky_pipe_layers_, nullptr);
    sky_pipe_layers_ = VK_NULL_HANDLE;
  }
  if (stars_pipe_) {
    vkDestroyPipeline(r_.device_, stars_pipe_, nullptr);
    stars_pipe_ = VK_NULL_HANDLE;
  }
  SkyShaderBundle sh;
  if (!create_sky_shaders(r_.device_, sh, error)) return false;
  SkyPipelineTargets targets{&sky_pipe_base_, &sky_pipe_layers_, &stars_pipe_, nullptr, nullptr};
  const VkFormat env_fmt = low_memory_mode_ ? r_.bloom_format() : VK_FORMAT_R16G16B16A16_SFLOAT;
  const VkResult res = build_sky_pipelines(r_.device_, r_.pipeline_cache(), r_.scene_format(), r_.depth_format_,
                                           env_fmt, r_.samples_, r_.post(), r_.reverse_z(), r_.vrs_supported(),
                                           sky_pipe_layout_, stars_pipe_layout_, sh, targets);
  destroy_sky_shaders(r_.device_, sh);
  VK_TRY(res, "rebuild sky pipelines");
  return true;
}

}  // namespace carview
