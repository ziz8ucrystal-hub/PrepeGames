#include "vulkan_renderer.h"
#include <android/log.h>
#include <cstring>
#include <cmath>
#include <cstdio>

#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, "HighwayVulkan", __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, "HighwayVulkan", __VA_ARGS__)

namespace {
struct QuadVertex { Vec2 pos; };

VkRenderPass createColorRP(VkDevice dev, VkFormat fmt, VkImageLayout finalLayout) {
    VkAttachmentDescription att{};
    att.format = fmt;
    att.samples = VK_SAMPLE_COUNT_1_BIT;
    att.loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    att.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    att.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    att.finalLayout = finalLayout;
    VkAttachmentReference ref{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
    VkSubpassDescription sub{};
    sub.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    sub.colorAttachmentCount = 1;
    sub.pColorAttachments = &ref;
    VkRenderPassCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    info.attachmentCount = 1;
    info.pAttachments = &att;
    info.subpassCount = 1;
    info.pSubpasses = &sub;
    VkRenderPass rp = VK_NULL_HANDLE;
    vkCreateRenderPass(dev, &info, nullptr, &rp);
    return rp;
}

VkRenderPass createSceneRP(VkDevice dev, VkFormat colorFmt, VkFormat depthFmt) {
    VkAttachmentDescription atts[2]{};
    atts[0].format = colorFmt;
    atts[0].samples = VK_SAMPLE_COUNT_1_BIT;
    atts[0].loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    atts[0].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    atts[0].initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    atts[0].finalLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

    atts[1].format = depthFmt;
    atts[1].samples = VK_SAMPLE_COUNT_1_BIT;
    atts[1].loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    atts[1].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    atts[1].initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    atts[1].finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;

    VkAttachmentReference cRef{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
    VkAttachmentReference dRef{1, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};
    VkSubpassDescription sub{};
    sub.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    sub.colorAttachmentCount = 1;
    sub.pColorAttachments = &cRef;
    sub.pDepthStencilAttachment = &dRef;

    VkRenderPassCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    info.attachmentCount = 2;
    info.pAttachments = atts;
    info.subpassCount = 1;
    info.pSubpasses = &sub;
    VkRenderPass rp = VK_NULL_HANDLE;
    vkCreateRenderPass(dev, &info, nullptr, &rp);
    return rp;
}

VkRenderPass createShadowRP(VkDevice dev, VkFormat depthFmt) {
    VkAttachmentDescription att{};
    att.format = depthFmt;
    att.samples = VK_SAMPLE_COUNT_1_BIT;
    att.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    att.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    att.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    att.finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
    VkAttachmentReference dRef{0, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};
    VkSubpassDescription sub{};
    sub.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    sub.pDepthStencilAttachment = &dRef;
    VkRenderPassCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    info.attachmentCount = 1;
    info.pAttachments = &att;
    info.subpassCount = 1;
    info.pSubpasses = &sub;
    VkRenderPass rp = VK_NULL_HANDLE;
    vkCreateRenderPass(dev, &info, nullptr, &rp);
    return rp;
}

VkFramebuffer createFB(VkDevice dev, VkRenderPass rp, const std::vector<VkImageView>& views, uint32_t w, uint32_t h) {
    VkFramebufferCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
    info.renderPass = rp;
    info.attachmentCount = static_cast<uint32_t>(views.size());
    info.pAttachments = views.data();
    info.width = w;
    info.height = h;
    info.layers = 1;
    VkFramebuffer fb = VK_NULL_HANDLE;
    vkCreateFramebuffer(dev, &info, nullptr, &fb);
    return fb;
}

VkDescriptorSetLayout createDSL(VkDevice dev, int uboCount, int samplerCount, int ssboCount = 0,
                                VkShaderStageFlags ssboStages = VK_SHADER_STAGE_VERTEX_BIT,
                                VkShaderStageFlags samplerStages = VK_SHADER_STAGE_FRAGMENT_BIT) {
    std::vector<VkDescriptorSetLayoutBinding> bindings;
    for (int i = 0; i < uboCount; ++i) {
        VkDescriptorSetLayoutBinding b{};
        b.binding = static_cast<uint32_t>(i);
        b.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        b.descriptorCount = 1;
        b.stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT | VK_SHADER_STAGE_COMPUTE_BIT;
        bindings.push_back(b);
    }
    for (int i = 0; i < samplerCount; ++i) {
        VkDescriptorSetLayoutBinding b{};
        b.binding = static_cast<uint32_t>(uboCount + i);
        b.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        b.descriptorCount = 1;
        b.stageFlags = samplerStages;
        bindings.push_back(b);
    }
    for (int i = 0; i < ssboCount; ++i) {
        VkDescriptorSetLayoutBinding b{};
        b.binding = static_cast<uint32_t>(uboCount + samplerCount + i);
        b.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        b.descriptorCount = 1;
        b.stageFlags = ssboStages;
        bindings.push_back(b);
    }
    VkDescriptorSetLayoutCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    info.bindingCount = static_cast<uint32_t>(bindings.size());
    info.pBindings = bindings.data();
    VkDescriptorSetLayout dsl = VK_NULL_HANDLE;
    vkCreateDescriptorSetLayout(dev, &info, nullptr, &dsl);
    return dsl;
}

VkPipelineLayout createPL(VkDevice dev, VkDescriptorSetLayout dsl, uint32_t pushSize = 0,
                          VkShaderStageFlags pushStages = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT) {
    VkPushConstantRange pcr{};
    pcr.stageFlags = pushStages;
    pcr.offset = 0;
    pcr.size = pushSize;
    VkPipelineLayoutCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    info.setLayoutCount = 1;
    info.pSetLayouts = &dsl;
    if (pushSize > 0) {
        info.pushConstantRangeCount = 1;
        info.pPushConstantRanges = &pcr;
    }
    VkPipelineLayout pl = VK_NULL_HANDLE;
    vkCreatePipelineLayout(dev, &info, nullptr, &pl);
    return pl;
}

VkPipeline createGraphicsPipeline(VkDevice dev, VkRenderPass rp, VkPipelineLayout pl,
                                  VkShaderModule vert, VkShaderModule frag,
                                  bool isQuad, bool depthTest, bool depthWrite,
                                  VkCullModeFlags cullMode, bool alphaBlend,
                                  bool hasColorAtt = true, bool isSkinned = false) {
    VkPipelineShaderStageCreateInfo stages[2]{};
    stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
    stages[0].module = vert;
    stages[0].pName = "main";
    stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    stages[1].module = frag;
    stages[1].pName = "main";

    VkVertexInputBindingDescription bind{};
    std::vector<VkVertexInputAttributeDescription> attrs;
    if (isQuad) {
        bind = {0, sizeof(QuadVertex), VK_VERTEX_INPUT_RATE_VERTEX};
        attrs.push_back({0, 0, VK_FORMAT_R32G32_SFLOAT, 0});
    } else if (isSkinned) {
        bind = {0, sizeof(SkinnedVertex), VK_VERTEX_INPUT_RATE_VERTEX};
        attrs.push_back({0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(SkinnedVertex, pos)});
        attrs.push_back({1, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(SkinnedVertex, normal)});
        attrs.push_back({2, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(SkinnedVertex, uv)});
        attrs.push_back({3, 0, VK_FORMAT_R32G32B32A32_UINT, offsetof(SkinnedVertex, joints)});
        attrs.push_back({4, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(SkinnedVertex, weights)});
    } else {
        bind = {0, sizeof(Vertex), VK_VERTEX_INPUT_RATE_VERTEX};
        attrs.push_back({0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Vertex, pos)});
        attrs.push_back({1, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Vertex, normal)});
        attrs.push_back({2, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(Vertex, uv)});
    }

    VkPipelineVertexInputStateCreateInfo vi{};
    vi.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    vi.vertexBindingDescriptionCount = 1;
    vi.pVertexBindingDescriptions = &bind;
    vi.vertexAttributeDescriptionCount = static_cast<uint32_t>(attrs.size());
    vi.pVertexAttributeDescriptions = attrs.data();

    VkPipelineInputAssemblyStateCreateInfo ia{};
    ia.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;

    VkPipelineViewportStateCreateInfo vp{};
    vp.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    vp.viewportCount = 1;
    vp.scissorCount = 1;

    VkPipelineRasterizationStateCreateInfo rs{};
    rs.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    rs.polygonMode = VK_POLYGON_MODE_FILL;
    rs.cullMode = cullMode;
    rs.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    rs.lineWidth = 1.0f;

    VkPipelineMultisampleStateCreateInfo ms{};
    ms.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

    VkPipelineDepthStencilStateCreateInfo ds{};
    ds.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
    ds.depthTestEnable = depthTest ? VK_TRUE : VK_FALSE;
    ds.depthWriteEnable = depthWrite ? VK_TRUE : VK_FALSE;
    ds.depthCompareOp = VK_COMPARE_OP_LESS_OR_EQUAL;

    VkPipelineColorBlendAttachmentState cbAtt{};
    cbAtt.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    if (alphaBlend) {
        cbAtt.blendEnable = VK_TRUE;
        cbAtt.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
        cbAtt.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        cbAtt.colorBlendOp = VK_BLEND_OP_ADD;
        cbAtt.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
        cbAtt.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        cbAtt.alphaBlendOp = VK_BLEND_OP_ADD;
    }

    VkPipelineColorBlendStateCreateInfo cb{};
    cb.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    cb.attachmentCount = hasColorAtt ? 1 : 0;
    cb.pAttachments = hasColorAtt ? &cbAtt : nullptr;

    VkDynamicState dynStates[2] = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR };
    VkPipelineDynamicStateCreateInfo dyn{};
    dyn.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
    dyn.dynamicStateCount = 2;
    dyn.pDynamicStates = dynStates;

    VkGraphicsPipelineCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    info.stageCount = 2;
    info.pStages = stages;
    info.pVertexInputState = &vi;
    info.pInputAssemblyState = &ia;
    info.pViewportState = &vp;
    info.pRasterizationState = &rs;
    info.pMultisampleState = &ms;
    info.pDepthStencilState = &ds;
    info.pColorBlendState = &cb;
    info.pDynamicState = &dyn;
    info.layout = pl;
    info.renderPass = rp;
    VkPipeline pipe = VK_NULL_HANDLE;
    vkCreateGraphicsPipelines(dev, VK_NULL_HANDLE, 1, &info, nullptr, &pipe);
    return pipe;
}

VkPipeline createComputePipeline(VkDevice dev, VkPipelineLayout pl, VkShaderModule comp) {
    VkPipelineShaderStageCreateInfo stage{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};
    stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    stage.module = comp;
    stage.pName = "main";
    VkComputePipelineCreateInfo info{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
    info.stage = stage;
    info.layout = pl;
    VkPipeline pipe = VK_NULL_HANDLE;
    vkCreateComputePipelines(dev, VK_NULL_HANDLE, 1, &info, nullptr, &pipe);
    return pipe;
}

void setVP(VkCommandBuffer cmd, uint32_t w, uint32_t h) {
    VkViewport vp{0.0f, 0.0f, static_cast<float>(w), static_cast<float>(h), 0.0f, 1.0f};
    VkRect2D sc{{0, 0}, {w, h}};
    vkCmdSetViewport(cmd, 0, 1, &vp);
    vkCmdSetScissor(cmd, 0, 1, &sc);
}
} // namespace

GPUMesh VulkanRenderer::uploadMesh(const MeshData& m) {
    GPUMesh out;
    out.indexCount = static_cast<uint32_t>(m.indices.size());
    VkDeviceSize vSize = m.vertices.size() * sizeof(Vertex);
    VkDeviceSize iSize = m.indices.size() * sizeof(uint32_t);

    VulkanBuffer vStg = ctx.createBuffer(vSize, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                                         VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    void* p = nullptr;
    vkMapMemory(ctx.device, vStg.memory, 0, vSize, 0, &p);
    std::memcpy(p, m.vertices.data(), vSize);
    vkUnmapMemory(ctx.device, vStg.memory);
    out.vb = ctx.createBuffer(vSize, VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                              VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    ctx.copyBuffer(vStg.buffer, out.vb.buffer, vSize);
    ctx.destroyBuffer(vStg);

    VulkanBuffer iStg = ctx.createBuffer(iSize, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                                         VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    vkMapMemory(ctx.device, iStg.memory, 0, iSize, 0, &p);
    std::memcpy(p, m.indices.data(), iSize);
    vkUnmapMemory(ctx.device, iStg.memory);
    out.ib = ctx.createBuffer(iSize, VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
                              VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    ctx.copyBuffer(iStg.buffer, out.ib.buffer, iSize);
    ctx.destroyBuffer(iStg);
    return out;
}

void VulkanRenderer::destroyMesh(GPUMesh& m) {
    ctx.destroyBuffer(m.vb);
    ctx.destroyBuffer(m.ib);
    m.indexCount = 0;
}

bool VulkanRenderer::init(ANativeWindow* window, AAssetManager* assets) {
    if (!ctx.init(window, assets)) return false;

    startTime = std::chrono::steady_clock::now();
    lastFpsTime = startTime;
    lastFrameTime = startTime;

    rpRGBA8 = createColorRP(ctx.device, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    rpHDRColor = createColorRP(ctx.device, VK_FORMAT_R16G16B16A16_SFLOAT, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    rpSceneHDR = createSceneRP(ctx.device, VK_FORMAT_R16G16B16A16_SFLOAT, VK_FORMAT_D32_SFLOAT);
    rpShadow = createShadowRP(ctx.device, VK_FORMAT_D32_SFLOAT);

    auto makeUBO = [&](size_t sz) {
        return ctx.createBuffer(sz, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                                VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    };
    auto makeSSBO = [&](size_t sz, VkBufferUsageFlags extraUsage = 0) {
        return ctx.createBuffer(sz, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | extraUsage,
                                VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    };

    uboBakeBuf = makeUBO(sizeof(BakeUBO));
    uboProbeBuf = makeUBO(sizeof(SkyUBO));
    for (int i = 0; i < MAX_FRAMES_IN_FLIGHT; ++i) {
        uboSkyBuf[i]        = makeUBO(sizeof(SkyUBO));
        uboRoadBuf[i]       = makeUBO(sizeof(RoadUBO));
        uboShadowBuf[i]     = makeUBO(sizeof(ShadowUBO));
        uboCityBuf[i]       = makeUBO(sizeof(CityUBO));
        uboCullMainBuf[i]   = makeUBO(sizeof(CullUBO));
        uboCullShadowBuf[i] = makeUBO(sizeof(CullUBO));
        uboBloomBuf[i]      = makeUBO(sizeof(BloomUBO));
        uboEffectBuf[i]     = makeUBO(sizeof(EffectUBO));
        uboTaaBuf[i]        = makeUBO(sizeof(TaaUBO));
        uboPostBuf[i]       = makeUBO(sizeof(PostUBO));

        ssboInstances[i]      = makeSSBO(WorldManager::MAX_GPU_INSTANCES * sizeof(InstanceDataGPU));
        ssboVisibleMain[i]    = makeSSBO(MAX_VISIBLE_SLOTS * sizeof(InstanceDataGPU));
        ssboVisibleShadow[i]  = makeSSBO(MAX_VISIBLE_SLOTS * sizeof(InstanceDataGPU));
        ssboDrawCmdsMain[i]   = makeSSBO(NUM_CITY_MESHES * sizeof(VkDrawIndexedIndirectCommand), VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT);
        ssboDrawCmdsShadow[i] = makeSSBO(NUM_CITY_MESHES * sizeof(VkDrawIndexedIndirectCommand), VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT);
        ssboNPCs[i]           = makeSSBO(64 * sizeof(NPCInstanceGPU));
        ssboBones[i]          = makeSSBO(64 * MAX_BONES * sizeof(Mat4));
        uboClusterBuf[i]      = makeUBO(sizeof(lighting::ClusterUBO));
        uboHistBuf[i]         = makeUBO(sizeof(HistUBO));
        ssboLights[i]         = makeSSBO(lighting::MAX_GPU_LIGHTS * sizeof(lighting::GPULight));
        ssboClusters[i]       = makeSSBO(lighting::CLUSTER_COUNT * lighting::CLUSTER_STRIDE * sizeof(uint32_t));
        ssboHistogram[i]      = makeSSBO(256 * sizeof(uint32_t), VK_BUFFER_USAGE_TRANSFER_DST_BIT);
    }

    world.init();
    physics.init();
    animSystem.init();
    audio.init();
    loadedGltf = GltfLoader::loadGLBFromAsset(assets, "models/prop.glb");
    createMeshes();
    createRenderTargets();
    createPipelines();
    bakeBrdfLUT(); // GPU split-sum LUT before first frame
    updateDescriptors();

    VkCommandBufferAllocateInfo cmdInfo{};
    cmdInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    cmdInfo.commandPool = ctx.commandPool;
    cmdInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    cmdInfo.commandBufferCount = MAX_FRAMES_IN_FLIGHT;
    vkAllocateCommandBuffers(ctx.device, &cmdInfo, frameCmd);

    VkSemaphoreCreateInfo semInfo{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
    VkFenceCreateInfo fInfo{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO, nullptr, VK_FENCE_CREATE_SIGNALED_BIT};
    for (int i = 0; i < MAX_FRAMES_IN_FLIGHT; ++i) {
        vkCreateSemaphore(ctx.device, &semInfo, nullptr, &semImageAvailable[i]);
        vkCreateSemaphore(ctx.device, &semInfo, nullptr, &semRenderFinished[i]);
        vkCreateFence(ctx.device, &fInfo, nullptr, &fenceInFlight[i]);
    }

    updateCameraPosition();
    updateSunDir();
    bakeDetailMap();
    applyQualityTier(2); // High + EnvProbe

    initialized = true;
    return true;
}

bool VulkanRenderer::createMeshes() {
    // Fullscreen quad
    {
        QuadVertex qv[4] = {{{-1, -1}}, {{1, -1}}, {{1, 1}}, {{-1, 1}}};
        uint32_t qi[6] = {0, 1, 2, 0, 2, 3};
        VulkanBuffer vStg = ctx.createBuffer(sizeof(qv), VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        void* p = nullptr;
        vkMapMemory(ctx.device, vStg.memory, 0, sizeof(qv), 0, &p);
        std::memcpy(p, qv, sizeof(qv));
        vkUnmapMemory(ctx.device, vStg.memory);
        meshQuad.vb = ctx.createBuffer(sizeof(qv), VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        ctx.copyBuffer(vStg.buffer, meshQuad.vb.buffer, sizeof(qv));
        ctx.destroyBuffer(vStg);

        VulkanBuffer iStg = ctx.createBuffer(sizeof(qi), VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        vkMapMemory(ctx.device, iStg.memory, 0, sizeof(qi), 0, &p);
        std::memcpy(p, qi, sizeof(qi));
        vkUnmapMemory(ctx.device, iStg.memory);
        meshQuad.ib = ctx.createBuffer(sizeof(qi), VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        ctx.copyBuffer(iStg.buffer, meshQuad.ib.buffer, sizeof(qi));
        ctx.destroyBuffer(iStg);
        meshQuad.indexCount = 6;
    }

    // Extended 240m highway + curb (snaps seamlessly every 24m)
    meshRoad = uploadMesh(MeshGen::createXZPlane(16.0f, 240.0f, 48, 160));
    meshCurb = uploadMesh(MeshGen::createBox(3.8f, 0.14f, 240.0f));
    meshSky  = uploadMesh(MeshGen::createSphere(180.0f, 32, 24));

    // City & Highway Instanced Mesh Archetypes
    cityMeshes[MESH_RAIL_BEAM]        = uploadMesh(MeshGen::createBox(0.08f, 0.11f, 104.0f));
    cityMeshes[MESH_RAIL_MID]         = uploadMesh(MeshGen::createBox(0.05f, 0.09f, 104.0f));
    cityMeshes[MESH_POST]             = uploadMesh(MeshGen::createBox(0.13f, 0.78f, 0.13f));
    cityMeshes[MESH_SPACER]           = uploadMesh(MeshGen::createBox(0.10f, 0.26f, 0.12f));
    cityMeshes[MESH_PEDESTAL]         = uploadMesh(MeshGen::createCylinder(0.22f, 0.26f, 0.42f, 8));
    cityMeshes[MESH_FLANGE]           = uploadMesh(MeshGen::createCylinder(0.18f, 0.19f, 0.05f, 12));
    cityMeshes[MESH_POLE]             = uploadMesh(MeshGen::createCylinder(0.068f, 0.125f, 6.1f, 12));
    cityMeshes[MESH_CAP]              = uploadMesh(MeshGen::createCylinder(0.075f, 0.075f, 0.08f, 12));
    cityMeshes[MESH_ARM]              = uploadMesh(MeshGen::createTubeCatmullRom(
        {{5.10f, 5.65f, 0}, {4.65f, 6.25f, 0}, {3.85f, 6.45f, 0}, {3.25f, 6.40f, 0}}, 14, 0.054f, 10));
    cityMeshes[MESH_HEAD]             = uploadMesh(MeshGen::createBox(0.68f, 0.11f, 0.30f));
    cityMeshes[MESH_FINS]             = uploadMesh(MeshGen::createBox(0.46f, 0.06f, 0.26f));
    cityMeshes[MESH_BULB]             = uploadMesh(MeshGen::createBox(0.42f, 0.03f, 0.22f));
    cityMeshes[MESH_GANTRY_PILLAR]    = uploadMesh(MeshGen::createCylinder(0.18f, 0.22f, 6.8f, 10));
    cityMeshes[MESH_GANTRY_CROSS]     = uploadMesh(MeshGen::createBox(11.0f, 0.28f, 0.28f));
    cityMeshes[MESH_SIGN_BOARD]       = uploadMesh(MeshGen::createBox(4.8f, 1.5f, 0.14f));
    cityMeshes[MESH_BUILDING_BOX]     = uploadMesh(MeshGen::createBox(1.0f, 1.0f, 1.0f));
    cityMeshes[MESH_TREE_TRUNK]       = uploadMesh(MeshGen::createCylinder(0.45f, 0.65f, 1.0f, 8));
    cityMeshes[MESH_TREE_CANOPY_LOD0] = uploadMesh(MeshGen::createSphere(1.0f, 12, 8));
    cityMeshes[MESH_TREE_CANOPY_LOD1] = uploadMesh(MeshGen::createSphere(1.0f, 6, 4));
    cityMeshes[MESH_CAR_BODY]         = uploadMesh(MeshGen::createBox(1.0f, 1.0f, 1.0f));
    cityMeshes[MESH_CAR_WHEEL]        = uploadMesh(MeshGen::createCylinder(1.0f, 1.0f, 1.0f, 12));
    cityMeshes[MESH_CONTACT_AO]       = uploadMesh(MeshGen::createXZPlane(1.0f, 1.0f, 1, 1));

    // Upload GPU-Skinned Humanoid NPC Mesh
    {
        SkinnedMeshData sm = animSystem.createHumanoidSkinnedMesh();
        meshSkinnedNPC.indexCount = static_cast<uint32_t>(sm.indices.size());
        VkDeviceSize vSize = sm.vertices.size() * sizeof(SkinnedVertex);
        VkDeviceSize iSize = sm.indices.size() * sizeof(uint32_t);
        VulkanBuffer vStg = ctx.createBuffer(vSize, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        void* sp = nullptr;
        vkMapMemory(ctx.device, vStg.memory, 0, vSize, 0, &sp);
        std::memcpy(sp, sm.vertices.data(), vSize);
        vkUnmapMemory(ctx.device, vStg.memory);
        meshSkinnedNPC.vb = ctx.createBuffer(vSize, VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        ctx.copyBuffer(vStg.buffer, meshSkinnedNPC.vb.buffer, vSize);
        ctx.destroyBuffer(vStg);

        VulkanBuffer iStg = ctx.createBuffer(iSize, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        vkMapMemory(ctx.device, iStg.memory, 0, iSize, 0, &sp);
        std::memcpy(sp, sm.indices.data(), iSize);
        vkUnmapMemory(ctx.device, iStg.memory);
        meshSkinnedNPC.ib = ctx.createBuffer(iSize, VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        ctx.copyBuffer(iStg.buffer, meshSkinnedNPC.ib.buffer, iSize);
        ctx.destroyBuffer(iStg);
    }

    // Upload procedural 64x64 Contact Shadow texture
    auto aoBytes = MeshGen::generateContactShadowRGBA(64);
    texContactAO = ctx.createImage(64, 64, 1, 1, VK_FORMAT_R8G8B8A8_UNORM,
                                   VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
    texContactAO.view = ctx.createImageView(texContactAO.image, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_ASPECT_COLOR_BIT);
    texContactAO.sampler = ctx.createSampler(VK_FILTER_LINEAR, VK_FILTER_LINEAR, VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE);
    VulkanBuffer aoStg = ctx.createBuffer(aoBytes.size(), VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                                          VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    void* p = nullptr;
    vkMapMemory(ctx.device, aoStg.memory, 0, aoBytes.size(), 0, &p);
    std::memcpy(p, aoBytes.data(), aoBytes.size());
    vkUnmapMemory(ctx.device, aoStg.memory);

    VkCommandBuffer cmd = ctx.beginSingleTimeCommands();
    ctx.transitionImageLayout(cmd, texContactAO.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    VkBufferImageCopy region{0, 0, 0, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {0, 0, 0}, {64, 64, 1}};
    vkCmdCopyBufferToImage(cmd, aoStg.buffer, texContactAO.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
    ctx.transitionImageLayout(cmd, texContactAO.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    ctx.endSingleTimeCommands(cmd);
    ctx.destroyBuffer(aoStg);

    // Split-sum BRDF LUT 256x256: image only here; baked on GPU by
    // bakeBrdfLUT() (brdf_lut.frag, true 64-sample Monte-Carlo GGX
    // integration merged from version B, replacing the CPU Karis approx).
    texBRDFLut = ctx.createImage(256, 256, 1, 1, VK_FORMAT_R16G16B16A16_SFLOAT,
                                 VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
    texBRDFLut.view = ctx.createImageView(texBRDFLut.image, VK_FORMAT_R16G16B16A16_SFLOAT, VK_IMAGE_ASPECT_COLOR_BIT);
    texBRDFLut.sampler = ctx.createSampler(VK_FILTER_LINEAR, VK_FILTER_LINEAR, VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE);
    fbBrdfLUT = createFB(ctx.device, rpHDRColor, {texBRDFLut.view}, 256, 256);
    return true;
}

bool VulkanRenderer::createRenderTargets() {
    auto createBakedTex = [&](uint32_t sz, VulkanImage& img, VkFramebuffer& fb) {
        uint32_t mips = static_cast<uint32_t>(std::floor(std::log2(sz))) + 1;
        img = ctx.createImage(sz, sz, mips, 1, VK_FORMAT_R8G8B8A8_UNORM,
                              VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT |
                              VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT);
        img.view = ctx.createImageView(img.image, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_ASPECT_COLOR_BIT, mips);
        img.sampler = ctx.createSampler(VK_FILTER_LINEAR, VK_FILTER_LINEAR, VK_SAMPLER_ADDRESS_MODE_REPEAT, ctx.maxAnisotropy, mips);
        VkImageView mip0 = ctx.createImageView(img.image, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_ASPECT_COLOR_BIT, 1);
        fb = createFB(ctx.device, rpRGBA8, {mip0}, sz, sz);
        vkDestroyImageView(ctx.device, mip0, nullptr);
    };

    if (texDetail.image == VK_NULL_HANDLE) {
        createBakedTex(512, texA_Low, fbBakeALow);
        createBakedTex(512, texB_Low, fbBakeBLow);
        createBakedTex(1024, texA_Med, fbBakeAMed);
        createBakedTex(1024, texB_Med, fbBakeBMed);
        createBakedTex(2048, texA_Epic, fbBakeAEpic);
        createBakedTex(2048, texB_Epic, fbBakeBEpic);
        createBakedTex(512, texDetail, fbDetail);

        uint32_t cubeMips = 8;
        cubeEnvProbe = ctx.createImage(128, 128, cubeMips, 6, VK_FORMAT_R16G16B16A16_SFLOAT,
                                       VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT |
                                       VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                                       VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT);
        cubeEnvProbe.view = ctx.createImageView(cubeEnvProbe.image, VK_FORMAT_R16G16B16A16_SFLOAT,
                                                VK_IMAGE_ASPECT_COLOR_BIT, cubeMips, 6, VK_IMAGE_VIEW_TYPE_CUBE);
        cubeEnvProbe.sampler = ctx.createSampler(VK_FILTER_LINEAR, VK_FILTER_LINEAR, VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE, 1.0f, cubeMips);
        for (uint32_t f = 0; f < 6; ++f) {
            VkImageViewCreateInfo ivInfo{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
            ivInfo.image = cubeEnvProbe.image;
            ivInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
            ivInfo.format = VK_FORMAT_R16G16B16A16_SFLOAT;
            ivInfo.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, f, 1};
            vkCreateImageView(ctx.device, &ivInfo, nullptr, &cubeFaceViews[f]);
            cubeFaceFBs[f] = createFB(ctx.device, rpHDRColor, {cubeFaceViews[f]}, 128, 128);
        }

        shadowImage = ctx.createImage(2048, 2048, 1, 1, VK_FORMAT_D32_SFLOAT,
                                      VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
        shadowImage.view = ctx.createImageView(shadowImage.image, VK_FORMAT_D32_SFLOAT, VK_IMAGE_ASPECT_DEPTH_BIT);
        shadowImage.sampler = ctx.createSampler(VK_FILTER_NEAREST, VK_FILTER_NEAREST, VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE);
        fbShadow = createFB(ctx.device, rpShadow, {shadowImage.view}, 2048, 2048);
    }

    // Internal HDR chain at governor scale; post pass upscales to swapchain.
    uint32_t w = std::max(2u, static_cast<uint32_t>(ctx.swapchainExtent.width * renderScale));
    uint32_t h = std::max(2u, static_cast<uint32_t>(ctx.swapchainExtent.height * renderScale));

    auto createHDRTarget = [&](uint32_t rw, uint32_t rh, VulkanImage& img, VkFramebuffer& fb) {
        img = ctx.createImage(rw, rh, 1, 1, VK_FORMAT_R16G16B16A16_SFLOAT,
                              VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
        img.view = ctx.createImageView(img.image, VK_FORMAT_R16G16B16A16_SFLOAT, VK_IMAGE_ASPECT_COLOR_BIT);
        img.sampler = ctx.createSampler(VK_FILTER_LINEAR, VK_FILTER_LINEAR, VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE);
        fb = createFB(ctx.device, rpHDRColor, {img.view}, rw, rh);
    };

    sceneColor = ctx.createImage(w, h, 1, 1, VK_FORMAT_R16G16B16A16_SFLOAT,
                                 VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
    sceneColor.view = ctx.createImageView(sceneColor.image, VK_FORMAT_R16G16B16A16_SFLOAT, VK_IMAGE_ASPECT_COLOR_BIT);
    sceneColor.sampler = ctx.createSampler(VK_FILTER_LINEAR, VK_FILTER_LINEAR, VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE);

    sceneDepth = ctx.createImage(w, h, 1, 1, VK_FORMAT_D32_SFLOAT,
                                 VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
    sceneDepth.view = ctx.createImageView(sceneDepth.image, VK_FORMAT_D32_SFLOAT, VK_IMAGE_ASPECT_DEPTH_BIT);
    sceneDepth.sampler = ctx.createSampler(VK_FILTER_NEAREST, VK_FILTER_NEAREST, VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE);
    fbScene = createFB(ctx.device, rpSceneHDR, {sceneColor.view, sceneDepth.view}, w, h);

    {   // Multi-scale bloom: half-res base + 4-level mip pyramid (down/up in post).
        uint32_t bw = std::max(2u, w >> 1), bh = std::max(2u, h >> 1);
        bloomColor = ctx.createImage(bw, bh, 5, 1, VK_FORMAT_R16G16B16A16_SFLOAT,
            VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT |
            VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT);
        bloomColor.view = ctx.createImageView(bloomColor.image, VK_FORMAT_R16G16B16A16_SFLOAT, VK_IMAGE_ASPECT_COLOR_BIT, 5);
        bloomColor.sampler = ctx.createSampler(VK_FILTER_LINEAR, VK_FILTER_LINEAR, VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE, 1.0f, 5);
        VkImageView mip0 = ctx.createImageView(bloomColor.image, VK_FORMAT_R16G16B16A16_SFLOAT, VK_IMAGE_ASPECT_COLOR_BIT, 1);
        fbBloom = createFB(ctx.device, rpHDRColor, {mip0}, bw, bh);
        vkDestroyImageView(ctx.device, mip0, nullptr);
    }
    createHDRTarget(w, h, compositeColor, fbComposite);
    createHDRTarget(w, h, historyColorA, fbHistoryA);
    createHDRTarget(w, h, historyColorB, fbHistoryB);
    return true;
}

void VulkanRenderer::destroyRenderTargets() {
    auto killFB = [&](VkFramebuffer& fb) { if (fb) { vkDestroyFramebuffer(ctx.device, fb, nullptr); fb = VK_NULL_HANDLE; } };
    killFB(fbScene); killFB(fbBloom); killFB(fbComposite); killFB(fbHistoryA); killFB(fbHistoryB);
    ctx.destroyImage(sceneColor); ctx.destroyImage(sceneDepth);
    ctx.destroyImage(bloomColor); ctx.destroyImage(compositeColor);
    ctx.destroyImage(historyColorA); ctx.destroyImage(historyColorB);
}

bool VulkanRenderer::createPipelines() {
    dslBake       = createDSL(ctx.device, 1, 0);
    dslBrdfLUT    = createDSL(ctx.device, 0, 0);
    dslSky        = createDSL(ctx.device, 1, 0);
    dslRoad       = createDSL(ctx.device, 1, 6, 2, VK_SHADER_STAGE_FRAGMENT_BIT);
    dslCityShadow = createDSL(ctx.device, 1, 0, 1, VK_SHADER_STAGE_VERTEX_BIT);
    dslCity       = createDSL(ctx.device, 1, 4, 3, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT);
    dslCull          = createDSL(ctx.device, 1, 0, 3, VK_SHADER_STAGE_COMPUTE_BIT);
    dslSkinnedShadow = createDSL(ctx.device, 1, 0, 2, VK_SHADER_STAGE_VERTEX_BIT);
    dslSkinned       = createDSL(ctx.device, 1, 4, 4, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT);
    dslCluster    = createDSL(ctx.device, 1, 0, 2, VK_SHADER_STAGE_COMPUTE_BIT);
    dslHistogram  = createDSL(ctx.device, 1, 1, 1, VK_SHADER_STAGE_COMPUTE_BIT, VK_SHADER_STAGE_COMPUTE_BIT);
    dslBloom      = createDSL(ctx.device, 1, 1);
    dslEffect     = createDSL(ctx.device, 1, 2);
    dslTaa        = createDSL(ctx.device, 1, 3);
    dslPost       = createDSL(ctx.device, 1, 2);

    plBake       = createPL(ctx.device, dslBake);
    plBrdfLUT    = createPL(ctx.device, dslBrdfLUT);
    plSky        = createPL(ctx.device, dslSky);
    plRoad       = createPL(ctx.device, dslRoad, sizeof(Mat4));
    plCityShadow = createPL(ctx.device, dslCityShadow, sizeof(Mat4) + sizeof(uint32_t), VK_SHADER_STAGE_VERTEX_BIT);
    plCity       = createPL(ctx.device, dslCity, sizeof(uint32_t), VK_SHADER_STAGE_VERTEX_BIT);
    plCull          = createPL(ctx.device, dslCull, 0, VK_SHADER_STAGE_COMPUTE_BIT);
    plSkinnedShadow = createPL(ctx.device, dslSkinnedShadow, sizeof(Mat4), VK_SHADER_STAGE_VERTEX_BIT);
    plCluster    = createPL(ctx.device, dslCluster, 0, VK_SHADER_STAGE_COMPUTE_BIT);
    plHistogram  = createPL(ctx.device, dslHistogram, 0, VK_SHADER_STAGE_COMPUTE_BIT);
    plSkinned       = createPL(ctx.device, dslSkinned);
    plBloom      = createPL(ctx.device, dslBloom);
    plEffect     = createPL(ctx.device, dslEffect);
    plTaa        = createPL(ctx.device, dslTaa);
    plPost       = createPL(ctx.device, dslPost);

    auto mod = [&](const char* name) { return ctx.loadShaderModule(std::string("shaders/") + name); };
    VkShaderModule vQuad       = mod("quad.vert.spv");
    VkShaderModule fBake       = mod("bake.frag.spv");
    VkShaderModule fBrdfLut    = mod("brdf_lut.frag.spv");
    VkShaderModule vSky        = mod("sky.vert.spv");
    VkShaderModule fSky        = mod("sky.frag.spv");
    VkShaderModule vRoad       = mod("road.vert.spv");
    VkShaderModule fRoad       = mod("road.frag.spv");
    VkShaderModule vCityShadow = mod("city_shadow.vert.spv");
    VkShaderModule fShad       = mod("prop_shadow.frag.spv");
    VkShaderModule vCity       = mod("city.vert.spv");
    VkShaderModule vSkinned    = mod("skinned.vert.spv");
    VkShaderModule vSkinnedSh  = mod("skinned_shadow.vert.spv");
    VkShaderModule fCity       = mod("city.frag.spv");
    VkShaderModule cCull       = mod("cull.comp.spv");
    VkShaderModule fBloom      = mod("bloom.frag.spv");
    VkShaderModule fEffect     = mod("effect.frag.spv");
    VkShaderModule fTaa        = mod("taa.frag.spv");
    VkShaderModule fPost       = mod("post.frag.spv");
    VkShaderModule cCluster    = mod("cluster_cull.comp.spv");
    VkShaderModule cHistogram  = mod("histogram.comp.spv");

    pipeBake       = createGraphicsPipeline(ctx.device, rpRGBA8, plBake, vQuad, fBake, true, false, false, VK_CULL_MODE_NONE, false);
    pipeBrdfLUT    = createGraphicsPipeline(ctx.device, rpHDRColor, plBrdfLUT, vQuad, fBrdfLut, true, false, false, VK_CULL_MODE_NONE, false);
    pipeSky        = createGraphicsPipeline(ctx.device, rpSceneHDR, plSky, vSky, fSky, false, true, false, VK_CULL_MODE_FRONT_BIT, false);
    pipeSkyProbe   = createGraphicsPipeline(ctx.device, rpHDRColor, plSky, vSky, fSky, false, false, false, VK_CULL_MODE_FRONT_BIT, false);
    pipeClusterCull = createComputePipeline(ctx.device, plCluster, cCluster);
    pipeHistogram   = createComputePipeline(ctx.device, plHistogram, cHistogram);
    pipeRoad       = createGraphicsPipeline(ctx.device, rpSceneHDR, plRoad, vRoad, fRoad, false, true, true, VK_CULL_MODE_BACK_BIT, false);
    pipeCityShadow = createGraphicsPipeline(ctx.device, rpShadow, plCityShadow, vCityShadow, fShad, false, true, true, VK_CULL_MODE_BACK_BIT, false, false);
    pipeCity       = createGraphicsPipeline(ctx.device, rpSceneHDR, plCity, vCity, fCity, false, true, true, VK_CULL_MODE_BACK_BIT, false);
    pipeCityAlpha  = createGraphicsPipeline(ctx.device, rpSceneHDR, plCity, vCity, fCity, false, true, false, VK_CULL_MODE_NONE, true);
    pipeCull          = createComputePipeline(ctx.device, plCull, cCull);
    pipeSkinnedShadow = createGraphicsPipeline(ctx.device, rpShadow, plSkinnedShadow, vSkinnedSh, fShad, false, true, true, VK_CULL_MODE_BACK_BIT, false, false, true);
    pipeSkinned       = createGraphicsPipeline(ctx.device, rpSceneHDR, plSkinned, vSkinned, fCity, false, true, true, VK_CULL_MODE_BACK_BIT, false, true, true);
    pipeBloom      = createGraphicsPipeline(ctx.device, rpHDRColor, plBloom, vQuad, fBloom, true, false, false, VK_CULL_MODE_NONE, false);
    pipeEffect     = createGraphicsPipeline(ctx.device, rpHDRColor, plEffect, vQuad, fEffect, true, false, false, VK_CULL_MODE_NONE, false);
    pipeTaa        = createGraphicsPipeline(ctx.device, rpHDRColor, plTaa, vQuad, fTaa, true, false, false, VK_CULL_MODE_NONE, false);
    pipePost       = createGraphicsPipeline(ctx.device, ctx.swapchainRenderPass, plPost, vQuad, fPost, true, false, false, VK_CULL_MODE_NONE, false);

    VkShaderModule mods[] = {vQuad, fBake, fBrdfLut, vSky, fSky, vRoad, fRoad, vCityShadow, fShad, vCity, fCity, vSkinned, vSkinnedSh, cCull, fBloom, fEffect, fTaa, fPost, cCluster, cHistogram};
    for (auto m : mods) if (m) vkDestroyShaderModule(ctx.device, m, nullptr);

    auto allocDS = [&](VkDescriptorSetLayout dsl) {
        VkDescriptorSetAllocateInfo info{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO, nullptr, ctx.descriptorPool, 1, &dsl};
        VkDescriptorSet ds = VK_NULL_HANDLE;
        vkAllocateDescriptorSets(ctx.device, &info, &ds);
        return ds;
    };

    dsBake = allocDS(dslBake);
    dsProbe = allocDS(dslSky);
    for (int i = 0; i < MAX_FRAMES_IN_FLIGHT; ++i) {
        dsSky[i]        = allocDS(dslSky);
        dsRoad[i]       = allocDS(dslRoad);
        dsCityShadow[i] = allocDS(dslCityShadow);
        dsCity[i]       = allocDS(dslCity);
        dsCullMain[i]   = allocDS(dslCull);
        dsCullShadow[i]    = allocDS(dslCull);
        dsSkinnedShadow[i] = allocDS(dslSkinnedShadow);
        dsSkinned[i]       = allocDS(dslSkinned);
        dsBloom[i]      = allocDS(dslBloom);
        dsEffect[i]     = allocDS(dslEffect);
        dsTaaA[i]       = allocDS(dslTaa);
        dsTaaB[i]       = allocDS(dslTaa);
        dsPostA[i]      = allocDS(dslPost);
        dsPostB[i]      = allocDS(dslPost);
        dsPostComp[i]   = allocDS(dslPost);
        dsCluster[i]    = allocDS(dslCluster);
        dsHistogram[i]  = allocDS(dslHistogram);
    }
    return true;
}

void VulkanRenderer::updateDescriptors() {
    auto writeUBO = [&](VkDescriptorSet ds, uint32_t binding, const VulkanBuffer& buf) {
        VkDescriptorBufferInfo bi{buf.buffer, 0, buf.size};
        VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, ds, binding, 0, 1,
                               VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, nullptr, &bi, nullptr};
        vkUpdateDescriptorSets(ctx.device, 1, &w, 0, nullptr);
    };
    auto writeSSBO = [&](VkDescriptorSet ds, uint32_t binding, const VulkanBuffer& buf) {
        VkDescriptorBufferInfo bi{buf.buffer, 0, buf.size};
        VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, ds, binding, 0, 1,
                               VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, nullptr, &bi, nullptr};
        vkUpdateDescriptorSets(ctx.device, 1, &w, 0, nullptr);
    };
    auto writeImg = [&](VkDescriptorSet ds, uint32_t binding, const VulkanImage& img,
                        VkImageLayout layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL) {
        VkDescriptorImageInfo ii{img.sampler, img.view, layout};
        VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, ds, binding, 0, 1,
                               VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &ii, nullptr, nullptr};
        vkUpdateDescriptorSets(ctx.device, 1, &w, 0, nullptr);
    };

    writeUBO(dsBake, 0, uboBakeBuf);
    writeUBO(dsProbe, 0, uboProbeBuf);

    const VulkanImage& mapA = (currentQuality == 0) ? texA_Low : (currentQuality >= 2 ? texA_Epic : texA_Med);
    const VulkanImage& mapB = (currentQuality == 0) ? texB_Low : (currentQuality >= 2 ? texB_Epic : texB_Med);
    // When GTAO/SSR/DOF are all off the effect pass is a pure copy: skip it
    // entirely and feed TAA/post/histogram straight from sceneColor.
    const VulkanImage& compSrc = effectPassNeeded() ? compositeColor : sceneColor;

    for (int i = 0; i < MAX_FRAMES_IN_FLIGHT; ++i) {
        writeUBO(dsSky[i], 0, uboSkyBuf[i]);

        writeUBO(dsCityShadow[i], 0, uboShadowBuf[i]);
        writeSSBO(dsCityShadow[i], 1, ssboVisibleShadow[i]);

        writeUBO(dsCity[i], 0, uboCityBuf[i]);
        writeImg(dsCity[i], 1, cubeEnvProbe);
        writeImg(dsCity[i], 2, texContactAO);
        writeImg(dsCity[i], 3, shadowImage, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL);
        writeImg(dsCity[i], 4, texBRDFLut);
        writeSSBO(dsCity[i], 5, ssboVisibleMain[i]);
        writeSSBO(dsCity[i], 6, ssboLights[i]);
        writeSSBO(dsCity[i], 7, ssboClusters[i]);

        writeUBO(dsCullMain[i], 0, uboCullMainBuf[i]);
        writeSSBO(dsCullMain[i], 1, ssboInstances[i]);
        writeSSBO(dsCullMain[i], 2, ssboVisibleMain[i]);
        writeSSBO(dsCullMain[i], 3, ssboDrawCmdsMain[i]);

        writeUBO(dsCullShadow[i], 0, uboCullShadowBuf[i]);
        writeSSBO(dsCullShadow[i], 1, ssboInstances[i]);
        writeSSBO(dsCullShadow[i], 2, ssboVisibleShadow[i]);
        writeSSBO(dsCullShadow[i], 3, ssboDrawCmdsShadow[i]);

        writeUBO(dsSkinnedShadow[i], 0, uboShadowBuf[i]);
        writeSSBO(dsSkinnedShadow[i], 1, ssboNPCs[i]);
        writeSSBO(dsSkinnedShadow[i], 2, ssboBones[i]);

        writeUBO(dsSkinned[i], 0, uboCityBuf[i]);
        writeImg(dsSkinned[i], 1, cubeEnvProbe);
        writeImg(dsSkinned[i], 2, texContactAO);
        writeImg(dsSkinned[i], 3, shadowImage, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL);
        writeImg(dsSkinned[i], 4, texBRDFLut);
        writeSSBO(dsSkinned[i], 5, ssboNPCs[i]);
        writeSSBO(dsSkinned[i], 6, ssboLights[i]);   // matches city.frag LIGHTS_BINDING
        writeSSBO(dsSkinned[i], 7, ssboClusters[i]); // matches city.frag CLUSTER_BINDING
        writeSSBO(dsSkinned[i], 8, ssboBones[i]);

        writeUBO(dsRoad[i], 0, uboRoadBuf[i]);
        writeImg(dsRoad[i], 1, mapA);
        writeImg(dsRoad[i], 2, mapB);
        writeImg(dsRoad[i], 3, texDetail);
        writeImg(dsRoad[i], 4, shadowImage, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL);
        writeImg(dsRoad[i], 5, cubeEnvProbe);
        writeImg(dsRoad[i], 6, texBRDFLut);
        writeSSBO(dsRoad[i], 7, ssboLights[i]);
        writeSSBO(dsRoad[i], 8, ssboClusters[i]);

        writeUBO(dsCluster[i], 0, uboClusterBuf[i]);
        writeSSBO(dsCluster[i], 1, ssboLights[i]);
        writeSSBO(dsCluster[i], 2, ssboClusters[i]);

        writeUBO(dsHistogram[i], 0, uboHistBuf[i]);
        writeImg(dsHistogram[i], 1, compSrc);
        writeSSBO(dsHistogram[i], 2, ssboHistogram[i]);

        writeUBO(dsBloom[i], 0, uboBloomBuf[i]);
        writeImg(dsBloom[i], 1, sceneColor);

        writeUBO(dsEffect[i], 0, uboEffectBuf[i]);
        writeImg(dsEffect[i], 1, sceneColor);
        writeImg(dsEffect[i], 2, sceneDepth, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL);

        writeUBO(dsTaaA[i], 0, uboTaaBuf[i]);
        writeImg(dsTaaA[i], 1, compSrc);
        writeImg(dsTaaA[i], 2, historyColorA);
        writeImg(dsTaaA[i], 3, sceneDepth, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL);

        writeUBO(dsTaaB[i], 0, uboTaaBuf[i]);
        writeImg(dsTaaB[i], 1, compSrc);
        writeImg(dsTaaB[i], 2, historyColorB);
        writeImg(dsTaaB[i], 3, sceneDepth, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL);

        writeUBO(dsPostA[i], 0, uboPostBuf[i]);
        writeImg(dsPostA[i], 1, historyColorA);
        writeImg(dsPostA[i], 2, bloomColor);

        writeUBO(dsPostB[i], 0, uboPostBuf[i]);
        writeImg(dsPostB[i], 1, historyColorB);
        writeImg(dsPostB[i], 2, bloomColor);

        writeUBO(dsPostComp[i], 0, uboPostBuf[i]);
        writeImg(dsPostComp[i], 1, compSrc);
        writeImg(dsPostComp[i], 2, bloomColor);
    }
}

void VulkanRenderer::bakeDetailMap() {
    bakeParams.uBakePass = 2;
    void* p = nullptr;
    vkMapMemory(ctx.device, uboBakeBuf.memory, 0, sizeof(BakeUBO), 0, &p);
    std::memcpy(p, &bakeParams, sizeof(BakeUBO));
    vkUnmapMemory(ctx.device, uboBakeBuf.memory);

    VkCommandBuffer cmd = ctx.beginSingleTimeCommands();
    VkRenderPassBeginInfo rp{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO, nullptr, rpRGBA8, fbDetail, {{0, 0}, {512, 512}}, 0, nullptr};
    vkCmdBeginRenderPass(cmd, &rp, VK_SUBPASS_CONTENTS_INLINE);
    setVP(cmd, 512, 512);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeBake);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, plBake, 0, 1, &dsBake, 0, nullptr);
    VkDeviceSize off = 0;
    vkCmdBindVertexBuffers(cmd, 0, 1, &meshQuad.vb.buffer, &off);
    vkCmdBindIndexBuffer(cmd, meshQuad.ib.buffer, 0, VK_INDEX_TYPE_UINT32);
    vkCmdDrawIndexed(cmd, meshQuad.indexCount, 1, 0, 0, 0);
    vkCmdEndRenderPass(cmd);
    ctx.generateMipmaps(cmd, texDetail.image, VK_FORMAT_R8G8B8A8_UNORM, 512, 512, texDetail.mipLevels);
    ctx.endSingleTimeCommands(cmd);
}

void VulkanRenderer::bakeRoadMaps(bool highRes) {
    uint32_t sz = (!highRes || currentQuality == 0) ? 512 : (currentQuality >= 2 ? 2048 : 1024);
    VkFramebuffer fbA = (!highRes || currentQuality == 0) ? fbBakeALow : (currentQuality >= 2 ? fbBakeAEpic : fbBakeAMed);
    VkFramebuffer fbB = (!highRes || currentQuality == 0) ? fbBakeBLow : (currentQuality >= 2 ? fbBakeBEpic : fbBakeBMed);
    VulkanImage& imgA = (!highRes || currentQuality == 0) ? texA_Low : (currentQuality >= 2 ? texA_Epic : texA_Med);
    VulkanImage& imgB = (!highRes || currentQuality == 0) ? texB_Low : (currentQuality >= 2 ? texB_Epic : texB_Med);

    VkCommandBuffer cmd = ctx.beginSingleTimeCommands();
    auto runPass = [&](int pass, VkFramebuffer fb, VulkanImage& img) {
        bakeParams.uBakePass = pass;
        void* p = nullptr;
        vkMapMemory(ctx.device, uboBakeBuf.memory, 0, sizeof(BakeUBO), 0, &p);
        std::memcpy(p, &bakeParams, sizeof(BakeUBO));
        vkUnmapMemory(ctx.device, uboBakeBuf.memory);

        VkRenderPassBeginInfo rp{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO, nullptr, rpRGBA8, fb, {{0, 0}, {sz, sz}}, 0, nullptr};
        vkCmdBeginRenderPass(cmd, &rp, VK_SUBPASS_CONTENTS_INLINE);
        setVP(cmd, sz, sz);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeBake);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, plBake, 0, 1, &dsBake, 0, nullptr);
        VkDeviceSize off = 0;
        vkCmdBindVertexBuffers(cmd, 0, 1, &meshQuad.vb.buffer, &off);
        vkCmdBindIndexBuffer(cmd, meshQuad.ib.buffer, 0, VK_INDEX_TYPE_UINT32);
        vkCmdDrawIndexed(cmd, meshQuad.indexCount, 1, 0, 0, 0);
        vkCmdEndRenderPass(cmd);
        ctx.generateMipmaps(cmd, img.image, VK_FORMAT_R8G8B8A8_UNORM, sz, sz, img.mipLevels);
    };
    runPass(0, fbA, imgA);
    runPass(1, fbB, imgB);
    ctx.endSingleTimeCommands(cmd);
    probeDirty = true;
}

void VulkanRenderer::bakeBrdfLUT() {
    // Merged from version B: render brdf_lut.frag (Hammersley + GGX
    // importance sampling) into the 256x256 LUT; sampled as
    // texture(uBRDFLut, vec2(NdotV, roughness)).rg by city/road.
    VkCommandBuffer cmd = ctx.beginSingleTimeCommands();
    VkRenderPassBeginInfo rp{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO, nullptr, rpHDRColor, fbBrdfLUT, {{0, 0}, {256, 256}}, 0, nullptr};
    vkCmdBeginRenderPass(cmd, &rp, VK_SUBPASS_CONTENTS_INLINE);
    setVP(cmd, 256, 256);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeBrdfLUT);
    VkDeviceSize off = 0;
    vkCmdBindVertexBuffers(cmd, 0, 1, &meshQuad.vb.buffer, &off);
    vkCmdBindIndexBuffer(cmd, meshQuad.ib.buffer, 0, VK_INDEX_TYPE_UINT32);
    vkCmdDrawIndexed(cmd, meshQuad.indexCount, 1, 0, 0, 0);
    vkCmdEndRenderPass(cmd);
    ctx.endSingleTimeCommands(cmd);
}

void VulkanRenderer::updateEnvProbe() {
    // Real IBL probe: render the atmospheric sky into all 6 cubemap faces
    // (one submission per face so the UBO update is ordered), then build
    // the mip chain = GGX-prefilter approximation + irradiance (deepest mip).
    static const Vec3 dirs[6] = {
        { 1, 0, 0}, {-1, 0, 0}, { 0, 1, 0}, { 0,-1, 0}, { 0, 0, 1}, { 0, 0,-1}
    };
    static const Vec3 ups[6] = {
        { 0,-1, 0}, { 0,-1, 0}, { 0, 0, 1}, { 0, 0,-1}, { 0,-1, 0}, { 0,-1, 0}
    };
    Mat4 proj = Mat4::perspectiveVulkan(90.0f, 1.0f, 0.5f, 400.0f);
    Vec3 probePos{camTarget.x, 2.2f, camTarget.z};
    Vec3 sunCol = lighting::sunRadianceFromElevation(sunDir.y);
    for (int f = 0; f < 6; ++f) {
        SkyUBO subo{};
        subo.uViewProj = Mat4::multiply(proj, Mat4::lookAt(probePos, probePos + dirs[f], ups[f]));
        subo.uCameraPos = {probePos.x, probePos.y, probePos.z, 1.0f};
        subo.uSunDir = {sunDir.x, sunDir.y, sunDir.z, 0.0f};
        subo.uTime = 0.0f;
        subo.uCloudShadow = cloudShadow;
        subo.uSunColor = {sunCol.x, sunCol.y, sunCol.z, 2.2f};
        subo.uAtmo = {0.0035f, 0.55f, 0.0f, 0.0f};
        void* pp = nullptr;
        vkMapMemory(ctx.device, uboProbeBuf.memory, 0, sizeof(SkyUBO), 0, &pp);
        std::memcpy(pp, &subo, sizeof(SkyUBO));
        vkUnmapMemory(ctx.device, uboProbeBuf.memory);

        VkCommandBuffer cmd = ctx.beginSingleTimeCommands();
        VkRenderPassBeginInfo rp{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO, nullptr, rpHDRColor, cubeFaceFBs[f], {{0, 0}, {128, 128}}, 0, nullptr};
        vkCmdBeginRenderPass(cmd, &rp, VK_SUBPASS_CONTENTS_INLINE);
        setVP(cmd, 128, 128);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeSkyProbe);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, plSky, 0, 1, &dsProbe, 0, nullptr);
        VkDeviceSize off = 0;
        vkCmdBindVertexBuffers(cmd, 0, 1, &meshSky.vb.buffer, &off);
        vkCmdBindIndexBuffer(cmd, meshSky.ib.buffer, 0, VK_INDEX_TYPE_UINT32);
        vkCmdDrawIndexed(cmd, meshSky.indexCount, 1, 0, 0, 0);
        vkCmdEndRenderPass(cmd);
        ctx.endSingleTimeCommands(cmd);
    }
    VkCommandBuffer cmd = ctx.beginSingleTimeCommands();
    ctx.transitionImageLayout(cmd, cubeEnvProbe.image, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                              VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, cubeEnvProbe.mipLevels, 6);
    ctx.generateMipmaps(cmd, cubeEnvProbe.image, VK_FORMAT_R16G16B16A16_SFLOAT, 128, 128, cubeEnvProbe.mipLevels, 6);
    ctx.endSingleTimeCommands(cmd);
    probeDirty = false;
}

void VulkanRenderer::resetTAAHistory() {
    historyValid = false;
    prevJitter.set(0, 0);
    currentJitter.set(0, 0);
}

void VulkanRenderer::updateCameraPosition() {
    float sinPhi = std::sin(camPhi);
    float x = camTarget.x + camRadius * sinPhi * std::sin(camTheta);
    float y = std::max(0.08f, camTarget.y + camRadius * std::cos(camPhi));
    float z = camTarget.z + camRadius * sinPhi * std::cos(camTheta);
    camPos.set(x, y, z);
}

void VulkanRenderer::updateSunDir() {
    float elev = sunElevDeg * 3.14159265f / 180.0f;
    float azim = sunAzimDeg * 3.14159265f / 180.0f;
    sunDir = Vec3{std::cos(elev) * std::sin(azim), std::sin(elev), std::cos(elev) * std::cos(azim)}.normalized();
    probeDirty = true;
}

void VulkanRenderer::renderFrame() {
    if (!initialized) return;

    const int fi = frameIdx % MAX_FRAMES_IN_FLIGHT;
    vkWaitForFences(ctx.device, 1, &fenceInFlight[fi], VK_TRUE, UINT64_MAX);
    uint32_t imgIdx = 0;
    VkResult acq = vkAcquireNextImageKHR(ctx.device, ctx.swapchain, UINT64_MAX, semImageAvailable[fi], VK_NULL_HANDLE, &imgIdx);
    if (acq == VK_ERROR_OUT_OF_DATE_KHR) return;

    vkResetFences(ctx.device, 1, &fenceInFlight[fi]);

    if (bakePending) {
        vkDeviceWaitIdle(ctx.device);
        bakeRoadMaps(true);
        bakePending = false;
    }
    if (probeDirty && roadParams.uUseProbe == 1) {
        vkDeviceWaitIdle(ctx.device);
        updateEnvProbe();
    }

    auto now = std::chrono::steady_clock::now();
    float elapsed = std::chrono::duration<float>(now - startTime).count();
    float rawDt = std::chrono::duration<float>(now - lastFrameTime).count();
    float dt = std::min(0.05f, rawDt);
    lastFrameTime = now;

    // Auto-60 dynamic resolution governor: frame-time EMA drives the
    // internal render scale (0.55..tier cap). Changes are rate-limited
    // and recreate only the HDR chain; post upscales to the panel.
    if (rawDt > 0.001f && rawDt < 0.25f)
        frameMsEma += (rawDt * 1000.0f - frameMsEma) * 0.06f;
    if (governorCooldown > 0) --governorCooldown;
    if (governorCooldown == 0 && frameIdx > 20) {
        float cap = (currentQuality == 0) ? 0.65f : (currentQuality == 1) ? 0.80f : 1.0f;
        float next = renderScale;
        if (frameMsEma > 17.8f) next = std::max(0.55f, renderScale - 0.07f);
        else if (frameMsEma < 13.2f) next = std::min(cap, renderScale + 0.05f);
        if (std::abs(next - renderScale) > 0.001f) {
            renderScale = next;
            governorCooldown = 45;
            vkDeviceWaitIdle(ctx.device);
            destroyRenderTargets();
            createRenderTargets();
            updateDescriptors();
            resetTAAHistory();
        }
    }

    if (camAnimating) {
        camTarget = Vec3::lerp(camTarget, camDestTarget, 0.12f);
        camTheta += (camDestTheta - camTheta) * 0.12f;
        camPhi   += (camDestPhi - camPhi) * 0.12f;
        camRadius += (camDestRadius - camRadius) * 0.12f;
        updateCameraPosition();
        if (std::abs(camRadius - camDestRadius) < 0.005f) camAnimating = false;
    }

    // Step Physics (4-Wheel Suspension Car + Dynamic Props) + World Streaming + AI + Skeletal Animation
    physics.step(dt, world.getActiveColliders());
    if (driveMode) {
        Vec3 fwd{std::sin(physics.playerCar.yaw), 0.0f, std::cos(physics.playerCar.yaw)};
        Vec3 desiredTarget = physics.playerCar.pos + Vec3{0.0f, 1.0f, 0.0f};
        Vec3 desiredPos    = physics.playerCar.pos - fwd * 6.8f + Vec3{0.0f, 2.55f, 0.0f};
        camTarget = Vec3::lerp(camTarget, desiredTarget, std::min(1.0f, dt * 10.0f));
        camPos    = Vec3::lerp(camPos, desiredPos, std::min(1.0f, dt * 8.0f));
    }
    world.update(camTarget, physics.playerCar.pos, dt, trafficDensity, trafficSpeedMul);
    animSystem.update(dt, elapsed, camTarget);
    audio.update(physics.playerCar.speedKmh, physics.playerCar.throttleInput, driveMode, world.getNearestTrafficDist(camPos));
    world.clampCamera(camPos, camTarget);

    uint32_t swapW = std::max(2u, ctx.swapchainExtent.width);
    uint32_t swapH = std::max(2u, ctx.swapchainExtent.height);
    uint32_t w = std::max(2u, static_cast<uint32_t>(swapW * renderScale));
    uint32_t h = std::max(2u, static_cast<uint32_t>(swapH * renderScale));
    float aspect = static_cast<float>(swapW) / static_cast<float>(swapH);

    Mat4 view = Mat4::lookAt(camPos, camTarget, {0, 1, 0});
    Mat4 projNoJitter = Mat4::perspectiveVulkan(46.0f, aspect, 0.05f, 280.0f);
    viewProjNoJitter = Mat4::multiply(projNoJitter, view);

    // 4 cascaded shadow maps in a 2x2 atlas (1024px each in the 2048 image),
    // practical splits, texel-snapped centers to kill shimmer.
    float cascadeSplitsArr[4];
    lighting::cascadeSplits(0.05f, 180.0f, 0.72f, cascadeSplitsArr);
    Mat4 cascadeVP[4];
    for (int c = 0; c < 4; ++c) {
        float ext = lighting::cascadeExtent(c);
        float texelWorld = (2.0f * ext) / 1024.0f;
        Vec3 center{std::floor(camTarget.x / texelWorld) * texelWorld, 0.0f,
                    std::floor(camTarget.z / texelWorld) * texelWorld};
        Vec3 lightPos = center + sunDir * (ext * 2.4f + 30.0f);
        Mat4 sv = Mat4::lookAt(lightPos, center, {0, 1, 0});
        Mat4 sp = Mat4::orthoVulkan(-ext, ext, -ext, ext, 1.0f, ext * 4.8f + 80.0f);
        cascadeVP[c] = Mat4::multiply(sp, sv);
    }
    Mat4 shadowVP = cascadeVP[3]; // widest cascade for culling/legacy UBO
    Vec3 sunColV = lighting::sunRadianceFromElevation(sunDir.y);
    Vec3 fogColV = lighting::fogColorFromSun(sunDir);
    float nightF = lighting::nightFactor(sunDir.y);

    static const float haltonX[8] = {0.5f, 0.25f, 0.75f, 0.125f, 0.625f, 0.375f, 0.875f, 0.0625f};
    static const float haltonY[8] = {0.3333f, 0.6666f, 0.1111f, 0.4444f, 0.7777f, 0.2222f, 0.5555f, 0.8888f};
    float px = 0.0f, py = 0.0f;
    if (enableTAA == 1 && roadParams.uDebugMode == 0) {
        px = (haltonX[frameIdx % 8] - 0.5f);
        py = (haltonY[frameIdx % 8] - 0.5f);
        currentJitter.set(px / static_cast<float>(w), py / static_cast<float>(h));
    } else {
        currentJitter.set(0.0f, 0.0f);
    }

    Mat4 projJitter = Mat4::perspectiveVulkan(46.0f, aspect, 0.05f, 280.0f, px, py, static_cast<float>(w), static_cast<float>(h));
    Mat4 viewProj = Mat4::multiply(projJitter, view);

    Vec4 sunClip = viewProjNoJitter.transform({sunDir.x * 140.0f + camPos.x, sunDir.y * 140.0f + camPos.y, sunDir.z * 140.0f + camPos.z, 1.0f});
    Vec2 sunScreen{0.5f, 0.5f};
    float sunVis = 0.0f;
    if (sunClip.w > 0.001f) {
        float ndcX = sunClip.x / sunClip.w;
        float ndcY = sunClip.y / sunClip.w;
        float ndcZ = sunClip.z / sunClip.w;
        sunScreen.set(ndcX * 0.5f + 0.5f, ndcY * 0.5f + 0.5f);
        sunVis = (ndcZ < 1.0f) ? 1.0f : 0.0f;
    }

    auto writeBuf = [&](const VulkanBuffer& buf, const void* data, size_t sz) {
        void* p = nullptr;
        vkMapMemory(ctx.device, buf.memory, 0, sz, 0, &p);
        std::memcpy(p, data, sz);
        vkUnmapMemory(ctx.device, buf.memory);
    };

    // Upload all streamed city + traffic + physics car/prop instances into SSBO
    std::vector<InstanceDataGPU> opInst = world.getOpaqueInstances();
    std::vector<InstanceDataGPU> trInst = world.getTransparentInstances();
    physics.appendPhysicsInstances(opInst, trInst);
    uint32_t totalInst = static_cast<uint32_t>(std::min<size_t>(opInst.size() + trInst.size(), WorldManager::MAX_GPU_INSTANCES));
    lastOpaqueCount = totalInst;
    if (totalInst > 0) {
        void* p = nullptr;
        vkMapMemory(ctx.device, ssboInstances[fi].memory, 0, totalInst * sizeof(InstanceDataGPU), 0, &p);
        uint32_t nOp = static_cast<uint32_t>(std::min<size_t>(opInst.size(), totalInst));
        if (nOp > 0) std::memcpy(p, opInst.data(), nOp * sizeof(InstanceDataGPU));
        uint32_t nTr = totalInst - nOp;
        if (nTr > 0) std::memcpy(static_cast<uint8_t*>(p) + nOp * sizeof(InstanceDataGPU), trInst.data(), nTr * sizeof(InstanceDataGPU));
        vkUnmapMemory(ctx.device, ssboInstances[fi].memory);
    }

    // Reset Indirect Draw Commands for all 22 mesh batches
    VkDrawIndexedIndirectCommand initCmds[NUM_CITY_MESHES]{};
    for (uint32_t m = 0; m < NUM_CITY_MESHES; ++m) {
        initCmds[m].indexCount = cityMeshes[m].indexCount;
        initCmds[m].instanceCount = 0;
        initCmds[m].firstIndex = 0;
        initCmds[m].vertexOffset = 0;
        initCmds[m].firstInstance = 0;
    }
    writeBuf(ssboDrawCmdsMain[fi], initCmds, sizeof(initCmds));
    writeBuf(ssboDrawCmdsShadow[fi], initCmds, sizeof(initCmds));

    const auto& npcList = animSystem.getNPCInstances();
    const auto& boneList = animSystem.getBonePalette();
    uint32_t npcCount = static_cast<uint32_t>(npcList.size());
    if (npcCount > 0) {
        writeBuf(ssboNPCs[fi], npcList.data(), npcCount * sizeof(NPCInstanceGPU));
        writeBuf(ssboBones[fi], boneList.data(), boneList.size() * sizeof(Mat4));
    }

    CullUBO cullMain{};
    Mat4::extractFrustumPlanes(viewProjNoJitter, cullMain.uFrustumPlanes);
    cullMain.uCameraPos = {camPos.x, camPos.y, camPos.z, 165.0f};
    cullMain.uTotalInstances = totalInst;
    cullMain.uMaxPerBatch = MAX_PER_BATCH;
    cullMain.uCullMode = 0;
    cullMain.uEnableLOD = static_cast<uint32_t>(enableLOD);
    writeBuf(uboCullMainBuf[fi], &cullMain, sizeof(cullMain));

    CullUBO cullShadow{};
    Mat4::extractFrustumPlanes(shadowVP, cullShadow.uFrustumPlanes);
    cullShadow.uCameraPos = {camPos.x, camPos.y, camPos.z, 95.0f};
    cullShadow.uTotalInstances = totalInst;
    cullShadow.uMaxPerBatch = MAX_PER_BATCH;
    cullShadow.uCullMode = 1;
    cullShadow.uEnableLOD = static_cast<uint32_t>(enableLOD);
    writeBuf(uboCullShadowBuf[fi], &cullShadow, sizeof(cullShadow));

    SkyUBO skyU{viewProj, {camPos.x, camPos.y, camPos.z, 1}, {sunDir.x, sunDir.y, sunDir.z, 0}, elapsed, cloudShadow};
    skyU.uSunColor = {sunColV.x, sunColV.y, sunColV.z, 2.2f};
    skyU.uAtmo = {0.0035f, 0.55f, 0.0f, 0.0f};
    writeBuf(uboSkyBuf[fi], &skyU, sizeof(skyU));

    ShadowUBO shU{shadowVP};
    writeBuf(uboShadowBuf[fi], &shU, sizeof(shU));

    CityUBO cityU{viewProj, shadowVP, {camPos.x, camPos.y, camPos.z, 1}, {sunDir.x, sunDir.y, sunDir.z, 0},
                  elapsed, shadowEnabled ? (1.0f / 2048.0f) : 0.0f,
                  roadParams.uUseProbe, shadowEnabled ? 1 : 0};
    for (int c = 0; c < 4; ++c) cityU.uCascade[c] = cascadeVP[c];
    cityU.uCascadeSplits = {cascadeSplitsArr[0], cascadeSplitsArr[1], cascadeSplitsArr[2], cascadeSplitsArr[3]};
    cityU.uSunColor = {sunColV.x, sunColV.y, sunColV.z, 1.0f};
    cityU.uFog = {fogColV.x, fogColV.y, fogColV.z, 0.0035f};
    cityU.uResolution = {static_cast<float>(w), static_cast<float>(h), 0.05f, 280.0f};
    writeBuf(uboCityBuf[fi], &cityU, sizeof(cityU));

    roadParams.uViewProj = viewProj;
    roadParams.uShadowMatrix = shadowVP;
    roadParams.uCameraPos = {camPos.x, camPos.y, camPos.z, 1};
    roadParams.uSunDir = {sunDir.x, sunDir.y, sunDir.z, 0};
    roadParams.uTime = elapsed;
    roadParams.uCloudShadow = cloudShadow;
    roadParams.uShadowTexel = shadowEnabled ? (1.0f / 2048.0f) : 0.0f;
    roadParams.uIsBaking = 0;
    for (int c = 0; c < 4; ++c) roadParams.uCascade[c] = cascadeVP[c];
    roadParams.uCascadeSplits = {cascadeSplitsArr[0], cascadeSplitsArr[1], cascadeSplitsArr[2], cascadeSplitsArr[3]};
    roadParams.uSunColor = {sunColV.x, sunColV.y, sunColV.z, 1.0f};
    roadParams.uFog = {fogColV.x, fogColV.y, fogColV.z, 0.0035f};
    roadParams.uResolution = {static_cast<float>(w), static_cast<float>(h), 0.05f, 280.0f};
    writeBuf(uboRoadBuf[fi], &roadParams, sizeof(roadParams));

    BloomUBO blU{sunScreen, sunVis, bloomStrength};
    writeBuf(uboBloomBuf[fi], &blU, sizeof(blU));

    effectParams.uProj = projJitter;
    effectParams.uInvProj = projJitter.inverted();
    effectParams.uResolution = {static_cast<float>(w), static_cast<float>(h)};
    effectParams.uTime = elapsed;
    effectParams.uWetness = roadParams.uWetness;
    effectParams.uDebugMode = roadParams.uDebugMode;
    writeBuf(uboEffectBuf[fi], &effectParams, sizeof(effectParams));

    TaaUBO taaU{viewProjNoJitter.inverted(), prevViewProjNoJitter, currentJitter, prevJitter,
                {static_cast<float>(w), static_cast<float>(h)}, historyValid ? 1 : 0};
    writeBuf(uboTaaBuf[fi], &taaU, sizeof(taaU));

    postParams.uTime = elapsed;
    postParams.uEnableBloom = enableBloom;
    postParams.uDebugMode = roadParams.uDebugMode;
    postParams.uExposure = autoExposure.exposure;
    writeBuf(uboPostBuf[fi], &postParams, sizeof(postParams));

    // Clustered forward lights: street-lamp spots + city point lights,
    // intensity scaled by night factor. Fixed budget, no allocation.
    {
        lighting::GPULight lights[lighting::MAX_GPU_LIGHTS];
        uint32_t nl = 0;
        // In full daylight clustered lights contribute ~nothing but cost a
        // per-fragment loop everywhere: submit zero lights (cull writes
        // count=0), they fade back in automatically at dusk.
        if (nightF > 0.03f) {
        float lampI = 26.0f * nightF + 0.6f;
        float zBase = std::floor(camTarget.z / 14.0f) * 14.0f;
        for (int i = -8; i <= 8 && nl < lighting::MAX_GPU_LIGHTS; ++i) {
            float z = zBase + i * 14.0f;
            lights[nl++] = {{2.96f, 6.35f, z, 17.0f}, {1.0f, 0.82f, 0.55f, lampI},
                            {0.0f, -1.0f, 0.0f, 0.42f}, {0.72f, 1.0f, 0.0f, 0.0f}};
            if (nl < lighting::MAX_GPU_LIGHTS)
                lights[nl++] = {{-4.4f, 6.35f, z + 7.0f, 17.0f}, {1.0f, 0.82f, 0.55f, lampI},
                                {0.0f, -1.0f, 0.0f, 0.42f}, {0.72f, 1.0f, 0.0f, 0.0f}};
        }
        for (int i = -6; i <= 6 && nl < lighting::MAX_GPU_LIGHTS; ++i) {
            float z = zBase + i * 24.0f;
            float side = (i % 2 == 0) ? 1.0f : -1.0f;
            lights[nl++] = {{side * 16.0f, 9.0f, z, 26.0f}, {0.75f, 0.85f, 1.0f, 14.0f * nightF},
                            {0.0f, -1.0f, 0.0f, -1.0f}, {1.0f, 0.0f, 0.0f, 0.0f}};
            if (nl < lighting::MAX_GPU_LIGHTS)
                lights[nl++] = {{-side * 22.0f, 14.0f, z + 12.0f, 30.0f}, {1.0f, 0.75f, 0.45f, 11.0f * nightF},
                                {0.0f, -1.0f, 0.0f, -1.0f}, {1.0f, 0.0f, 0.0f, 0.0f}};
        }
        }
        gpuLightCount = nl;
        writeBuf(ssboLights[fi], lights, nl * sizeof(lighting::GPULight));
        lighting::ClusterUBO cubo{};
        cubo.uView = view;
        float tanHalf = std::tan(46.0f * 0.5f * 3.14159265f / 180.0f);
        cubo.uProjParams = {tanHalf * aspect, tanHalf, 0.05f, 280.0f};
        cubo.uLightCount = nl;
        writeBuf(uboClusterBuf[fi], &cubo, sizeof(cubo));
        HistUBO hubo{};
        hubo.uResolution = {static_cast<float>(w), static_cast<float>(h)};
        writeBuf(uboHistBuf[fi], &hubo, sizeof(hubo));
        // Read back last use of this frame slot's histogram (2 frames old, no stall).
        {
            uint32_t bins[256];
            void* hp = nullptr;
            vkMapMemory(ctx.device, ssboHistogram[fi].memory, 0, sizeof(bins), 0, &hp);
            std::memcpy(bins, hp, sizeof(bins));
            vkUnmapMemory(ctx.device, ssboHistogram[fi].memory);
            autoExposure.update(bins, dt);
            postParams.uExposure = autoExposure.exposure;
            writeBuf(uboPostBuf[fi], &postParams, sizeof(postParams));
        }
    }

    VkCommandBuffer cmd = frameCmd[fi];
    vkResetCommandBuffer(cmd, 0);
    VkCommandBufferBeginInfo bInfo{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    vkBeginCommandBuffer(cmd, &bInfo);

    auto bindMesh = [&](const GPUMesh& m) {
        VkDeviceSize off = 0;
        vkCmdBindVertexBuffers(cmd, 0, 1, &m.vb.buffer, &off);
        vkCmdBindIndexBuffer(cmd, m.ib.buffer, 0, VK_INDEX_TYPE_UINT32);
    };

    // 0. GPU Compute Frustum & Distance LOD Culling Pass
    if (totalInst > 0) {
        uint32_t groups = (totalInst + 63u) / 64u;
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pipeCull);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, plCull, 0, 1, &dsCullMain[fi], 0, nullptr);
        vkCmdDispatch(cmd, groups, 1, 1);

        if (shadowEnabled) {
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, plCull, 0, 1, &dsCullShadow[fi], 0, nullptr);
            vkCmdDispatch(cmd, groups, 1, 1);
        }

        VkMemoryBarrier memBar{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
        memBar.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
        memBar.dstAccessMask = VK_ACCESS_INDIRECT_COMMAND_READ_BIT | VK_ACCESS_SHADER_READ_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                             VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT | VK_PIPELINE_STAGE_VERTEX_SHADER_BIT,
                             0, 1, &memBar, 0, nullptr, 0, nullptr);
    }

    // 0b. Clustered light culling (compute) -> fragment lighting
    {
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pipeClusterCull);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, plCluster, 0, 1, &dsCluster[fi], 0, nullptr);
        vkCmdDispatch(cmd, (lighting::CLUSTER_COUNT + 63u) / 64u, 1, 1);
        VkMemoryBarrier memBar{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
        memBar.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
        memBar.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                             VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                             0, 1, &memBar, 0, nullptr, 0, nullptr);
    }

    // 1. Cascaded Shadow Pass: 4 cascades into 2x2 atlas quadrants
    if (shadowEnabled) {
        VkClearValue shClear{};
        shClear.depthStencil = {1.0f, 0};
        VkRenderPassBeginInfo rpSh{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO, nullptr, rpShadow, fbShadow, {{0,0}, {2048, 2048}}, 1, &shClear};
        vkCmdBeginRenderPass(cmd, &rpSh, VK_SUBPASS_CONTENTS_INLINE);
        int cascadeCount = (currentQuality >= 3) ? 4 : 3;
        for (int c = 0; c < cascadeCount; ++c) {
            VkViewport vp{static_cast<float>((c % 2) * 1024), static_cast<float>((c / 2) * 1024), 1024.0f, 1024.0f, 0.0f, 1.0f};
            VkRect2D sc{{(c % 2) * 1024, (c / 2) * 1024}, {1024, 1024}};
            vkCmdSetViewport(cmd, 0, 1, &vp);
            vkCmdSetScissor(cmd, 0, 1, &sc);
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeCityShadow);
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, plCityShadow, 0, 1, &dsCityShadow[fi], 0, nullptr);
            for (uint32_t m = 0; m < MESH_CONTACT_AO; ++m) {
                struct ShadowPush { Mat4 vp; uint32_t batchOffset; } push{cascadeVP[c], m * MAX_PER_BATCH};
                vkCmdPushConstants(cmd, plCityShadow, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(push), &push);
                bindMesh(cityMeshes[m]);
                vkCmdDrawIndexedIndirect(cmd, ssboDrawCmdsShadow[fi].buffer,
                                         m * sizeof(VkDrawIndexedIndirectCommand), 1, sizeof(VkDrawIndexedIndirectCommand));
            }
            if (npcCount > 0) {
                vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeSkinnedShadow);
                vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, plSkinnedShadow, 0, 1, &dsSkinnedShadow[fi], 0, nullptr);
                vkCmdPushConstants(cmd, plSkinnedShadow, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(Mat4), &cascadeVP[c]);
                bindMesh(meshSkinnedNPC);
                vkCmdDrawIndexed(cmd, meshSkinnedNPC.indexCount, npcCount, 0, 0, 0);
            }
        }
        vkCmdEndRenderPass(cmd);
    }

    // 2. Main Scene HDR Pass (Sky + Infinite Snapped Road + GPU-Culled Multi-Material City)
    {
        VkClearValue clears[2]{};
        clears[0].color = {{0.05f, 0.08f, 0.14f, 1.0f}};
        clears[1].depthStencil = {1.0f, 0};
        VkRenderPassBeginInfo rpSc{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO, nullptr, rpSceneHDR, fbScene, {{0,0}, {w, h}}, 2, clears};
        vkCmdBeginRenderPass(cmd, &rpSc, VK_SUBPASS_CONTENTS_INLINE);
        setVP(cmd, w, h);

        // Infinite Snapped Road & Curb (tiles seamlessly every 24m in Z)
        float roadSnapZ = std::floor(camTarget.z / 24.0f) * 24.0f;
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeRoad);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, plRoad, 0, 1, &dsRoad[fi], 0, nullptr);
        Mat4 roadM = Mat4::translate(0.0f, 0.0f, roadSnapZ);
        vkCmdPushConstants(cmd, plRoad, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(Mat4), &roadM);
        bindMesh(meshRoad);
        vkCmdDrawIndexed(cmd, meshRoad.indexCount, 1, 0, 0, 0);

        Mat4 curbM = Mat4::translate(6.12f, 0.07f, roadSnapZ);
        vkCmdPushConstants(cmd, plRoad, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(Mat4), &curbM);
        bindMesh(meshCurb);
        vkCmdDrawIndexed(cmd, meshCurb.indexCount, 1, 0, 0, 0);

        // GPU-Culled Multi-Material City + Traffic Indirect Draw
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeCity);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, plCity, 0, 1, &dsCity[fi], 0, nullptr);
        for (uint32_t m = 0; m < MESH_CONTACT_AO; ++m) {
            uint32_t batchOffset = m * MAX_PER_BATCH;
            vkCmdPushConstants(cmd, plCity, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(uint32_t), &batchOffset);
            bindMesh(cityMeshes[m]);
            vkCmdDrawIndexedIndirect(cmd, ssboDrawCmdsMain[fi].buffer,
                                     m * sizeof(VkDrawIndexedIndirectCommand), 1, sizeof(VkDrawIndexedIndirectCommand));
        }

        // Transparent Contact AO Discs
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeCityAlpha);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, plCity, 0, 1, &dsCity[fi], 0, nullptr);
        {
            uint32_t batchOffset = MESH_CONTACT_AO * MAX_PER_BATCH;
            vkCmdPushConstants(cmd, plCity, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(uint32_t), &batchOffset);
            bindMesh(cityMeshes[MESH_CONTACT_AO]);
            vkCmdDrawIndexedIndirect(cmd, ssboDrawCmdsMain[fi].buffer,
                                     MESH_CONTACT_AO * sizeof(VkDrawIndexedIndirectCommand), 1, sizeof(VkDrawIndexedIndirectCommand));
        }

        if (npcCount > 0) {
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeSkinned);
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, plSkinned, 0, 1, &dsSkinned[fi], 0, nullptr);
            bindMesh(meshSkinnedNPC);
            vkCmdDrawIndexed(cmd, meshSkinnedNPC.indexCount, npcCount, 0, 0, 0);
        }

        // Sky dome LAST: depth test (LESS_OR_EQUAL, no write) means the
        // expensive FBM-cloud shader only runs on pixels not covered by
        // road/city instead of the whole screen before overdraw.
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeSky);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, plSky, 0, 1, &dsSky[fi], 0, nullptr);
        bindMesh(meshSky);
        vkCmdDrawIndexed(cmd, meshSky.indexCount, 1, 0, 0, 0);

        vkCmdEndRenderPass(cmd);
    }

    // 3. Half-Res Bloom + Volumetric Sun Shafts
    if (enableBloom == 1 && roadParams.uDebugMode == 0) {
        uint32_t hw = std::max(2u, w >> 1), hh = std::max(2u, h >> 1);
        VkRenderPassBeginInfo rpBl{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO, nullptr, rpHDRColor, fbBloom, {{0,0}, {hw, hh}}, 0, nullptr};
        vkCmdBeginRenderPass(cmd, &rpBl, VK_SUBPASS_CONTENTS_INLINE);
        setVP(cmd, hw, hh);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeBloom);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, plBloom, 0, 1, &dsBloom[fi], 0, nullptr);
        bindMesh(meshQuad);
        vkCmdDrawIndexed(cmd, meshQuad.indexCount, 1, 0, 0, 0);
        vkCmdEndRenderPass(cmd);
        // Build the bloom mip pyramid for multi-scale post sampling.
        ctx.transitionImageLayout(cmd, bloomColor.image, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                                  VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 5, 1);
        ctx.generateMipmaps(cmd, bloomColor.image, VK_FORMAT_R16G16B16A16_SFLOAT, hw, hh, 5, 1);
    }

    // 4. Stage A: Linear GTAO + Depth SSR -> compositeColor
    // Skipped entirely when all three are off (descriptors then read
    // sceneColor directly) - saves a full-res HDR copy pass per frame.
    if (effectPassNeeded()) {
        VkRenderPassBeginInfo rpEf{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO, nullptr, rpHDRColor, fbComposite, {{0,0}, {w, h}}, 0, nullptr};
        vkCmdBeginRenderPass(cmd, &rpEf, VK_SUBPASS_CONTENTS_INLINE);
        setVP(cmd, w, h);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeEffect);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, plEffect, 0, 1, &dsEffect[fi], 0, nullptr);
        bindMesh(meshQuad);
        vkCmdDrawIndexed(cmd, meshQuad.indexCount, 1, 0, 0, 0);
        vkCmdEndRenderPass(cmd);
    }

    // 4b. Luminance histogram (quarter-res compute) for auto-exposure.
    {
        vkCmdFillBuffer(cmd, ssboHistogram[fi].buffer, 0, 256 * sizeof(uint32_t), 0);
        VkMemoryBarrier memBar{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
        memBar.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        memBar.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT,
                             VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                             0, 1, &memBar, 0, nullptr, 0, nullptr);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pipeHistogram);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, plHistogram, 0, 1, &dsHistogram[fi], 0, nullptr);
        vkCmdDispatch(cmd, (w / 4 + 15u) / 16u, (h / 4 + 15u) / 16u, 1);
    }

    // 5. Stage B: Motion-Vector YCoCg TAA -> writeHist
    VkDescriptorSet postDS = dsPostComp[fi];
    if (enableTAA == 1 && roadParams.uDebugMode == 0) {
        VkFramebuffer writeFB = (historyIdx == 0) ? fbHistoryB : fbHistoryA;
        VkDescriptorSet taaDS = (historyIdx == 0) ? dsTaaA[fi] : dsTaaB[fi];
        postDS = (historyIdx == 0) ? dsPostB[fi] : dsPostA[fi];

        VkRenderPassBeginInfo rpTa{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO, nullptr, rpHDRColor, writeFB, {{0,0}, {w, h}}, 0, nullptr};
        vkCmdBeginRenderPass(cmd, &rpTa, VK_SUBPASS_CONTENTS_INLINE);
        setVP(cmd, w, h);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeTaa);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, plTaa, 0, 1, &taaDS, 0, nullptr);
        bindMesh(meshQuad);
        vkCmdDrawIndexed(cmd, meshQuad.indexCount, 1, 0, 0, 0);
        vkCmdEndRenderPass(cmd);

        historyIdx = 1 - historyIdx;
        historyValid = true;
    } else {
        resetTAAHistory();
    }

    // 6. Stage C: Final Swapchain ACES + Bloom + Color Grading + IGN
    {
        VkClearValue clear{};
        clear.color = {{0, 0, 0, 1}};
        VkRenderPassBeginInfo rpSw{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO, nullptr, ctx.swapchainRenderPass,
                                   ctx.swapchainFramebuffers[imgIdx], {{0,0}, {swapW, swapH}}, 1, &clear};
        vkCmdBeginRenderPass(cmd, &rpSw, VK_SUBPASS_CONTENTS_INLINE);
        setVP(cmd, swapW, swapH);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipePost);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, plPost, 0, 1, &postDS, 0, nullptr);
        bindMesh(meshQuad);
        vkCmdDrawIndexed(cmd, meshQuad.indexCount, 1, 0, 0, 0);
        vkCmdEndRenderPass(cmd);
    }

    vkEndCommandBuffer(cmd);

    VkPipelineStageFlags waitStage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    submit.waitSemaphoreCount = 1;
    submit.pWaitSemaphores = &semImageAvailable[fi];
    submit.pWaitDstStageMask = &waitStage;
    submit.commandBufferCount = 1;
    submit.pCommandBuffers = &cmd;
    submit.signalSemaphoreCount = 1;
    submit.pSignalSemaphores = &semRenderFinished[fi];
    vkQueueSubmit(ctx.graphicsQueue, 1, &submit, fenceInFlight[fi]);

    VkPresentInfoKHR present{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
    present.waitSemaphoreCount = 1;
    present.pWaitSemaphores = &semRenderFinished[fi];
    present.swapchainCount = 1;
    present.pSwapchains = &ctx.swapchain;
    present.pImageIndices = &imgIdx;
    vkQueuePresentKHR(ctx.graphicsQueue, &present);

    prevViewProjNoJitter = viewProjNoJitter;
    prevJitter = currentJitter;
    frameIdx++;
    fpsFrames++;
    if (std::chrono::duration_cast<std::chrono::milliseconds>(now - lastFpsTime).count() >= 500) {
        double ms = std::chrono::duration<double, std::milli>(now - lastFpsTime).count();
        currentFps = static_cast<int>(std::round((fpsFrames * 1000.0) / ms));
        fpsFrames = 0;
        lastFpsTime = now;
    }
}

void VulkanRenderer::resize(ANativeWindow* window, uint32_t w, uint32_t h) {
    if (!initialized) return;
    vkDeviceWaitIdle(ctx.device);
    ctx.recreateSwapchain(window, w, h);
    destroyRenderTargets();
    createRenderTargets();
    updateDescriptors();
    resetTAAHistory();
}

void VulkanRenderer::onTouchOrbit(float dx, float dy) {
    camAnimating = false;
    camTheta -= dx * 0.006f;
    camPhi = std::clamp(camPhi - dy * 0.006f, 0.06f, 1.42f);
    updateCameraPosition();
}

void VulkanRenderer::onTouchPan(float dx, float dy) {
    camAnimating = false;
    float panSpeed = camRadius * 0.0016f;
    Vec3 forward = (camTarget - camPos);
    forward.y = 0.0f;
    forward = forward.normalized();
    Vec3 right = Vec3::cross(forward, {0, 1, 0}).normalized();
    camTarget = camTarget + right * (-dx * panSpeed) + forward * (dy * panSpeed);
    camTarget.x = std::clamp(camTarget.x, -180.0f, 180.0f);
    camTarget.z = std::clamp(camTarget.z, -1000.0f, 1000.0f);
    updateCameraPosition();
}

void VulkanRenderer::onPinchZoom(float factor) {
    camAnimating = false;
    camRadius = std::clamp(camRadius * factor, 0.12f, 95.0f);
    updateCameraPosition();
}

void VulkanRenderer::setCameraPreset(int presetIdx) {
    struct Preset { Vec3 target; float theta, phi, radius; };
    static const Preset presets[6] = {
        {{0.2f, 0.1f, 0.0f},   0.42f, 0.62f, 8.5f},   // 0: Highway Overview
        {{0.0f, 0.0f, -4.0f},  0.35f, 0.72f, 34.0f},  // 1: Aerial
        {{-1.2f, 0.05f, 0.5f}, 0.12f, 0.92f, 3.2f},   // 2: Tire Ruts
        {{0.15f, 0.05f, 0.2f}, 0.35f, 0.58f, 0.22f},  // 3: 15cm Micro
        {{4.22f, 0.10f, 0.5f},-0.55f, 0.80f, 1.65f},  // 4: Curb
        {{12.0f, 6.0f, -8.0f}, 0.68f, 0.96f, 58.0f}   // 5: City Skyline
    };
    if (presetIdx < 0 || presetIdx >= 6) return;
    camDestTarget = presets[presetIdx].target;
    camDestTheta  = presets[presetIdx].theta;
    camDestPhi    = presets[presetIdx].phi;
    camDestRadius = presets[presetIdx].radius;
    camAnimating = true;
    resetTAAHistory();
}

void VulkanRenderer::applyQualityTier(int tier) {
    currentQuality = std::clamp(tier, 0, 3);
    if (currentQuality == 0) {
        shadowEnabled = false;
        roadParams.uUseProbe = 0;
        roadParams.uPomMaxSteps = 6;
        enableTAA = 0; enableBloom = 0;
        effectParams.uEnableGTAO = 0; effectParams.uEnableSSR = 0;
        renderScale = 0.60f;
        world.setStreamRadius(1);
    } else if (currentQuality == 1) {
        shadowEnabled = true; shadowRes = 1024;
        roadParams.uUseProbe = 0;
        roadParams.uPomMaxSteps = 10;
        enableTAA = 1; enableBloom = 1;
        effectParams.uEnableGTAO = 0; effectParams.uEnableSSR = 0;
        renderScale = 0.72f;
        world.setStreamRadius(2);
    } else if (currentQuality == 2) {
        shadowEnabled = true; shadowRes = 2048;
        roadParams.uUseProbe = 1;
        roadParams.uPomMaxSteps = 8;
        enableTAA = 1; enableBloom = 1;
        effectParams.uEnableGTAO = 0; effectParams.uEnableSSR = 0;
        renderScale = 0.80f; // governor raises toward 1.0 when headroom allows
        world.setStreamRadius(2);
    } else {
        shadowEnabled = true; shadowRes = 2048;
        roadParams.uUseProbe = 1;
        roadParams.uPomMaxSteps = 12;
        renderScale = 1.0f;
        enableTAA = 1; enableBloom = 1;
        effectParams.uEnableGTAO = 1; effectParams.uEnableSSR = 1;
        world.setStreamRadius(3);
    }
    if (initialized) {
        vkDeviceWaitIdle(ctx.device);
        destroyRenderTargets();
        createRenderTargets();
        updateDescriptors();
    }
    bakeRoadMaps(true);
    resetTAAHistory();
}

void VulkanRenderer::setBakeParams(float macroCrack, float microCrack, float warpStrength,
                                   float tarAmount, float edgeChip, float dirtFill, float paintWear) {
    bakeParams.uMacroCrack = macroCrack;
    bakeParams.uMicroCrack = microCrack;
    bakeParams.uWarpStrength = warpStrength;
    bakeParams.uTarAmount = tarAmount;
    bakeParams.uEdgeChip = edgeChip;
    bakeParams.uDirtFill = dirtFill;
    bakeParams.uPaintWear = paintWear;
    bakePending = true;
}

void VulkanRenderer::setRoadParams(float pomDepth, float normalStrength, float detailStrength, float wetness) {
    roadParams.uPomDepth = pomDepth;
    roadParams.uNormalStrength = normalStrength;
    roadParams.uDetailStrength = detailStrength;
    roadParams.uWetness = wetness;
}

void VulkanRenderer::setSunParams(float elevDeg, float azimDeg, float cloudShadow_) {
    sunElevDeg = elevDeg;
    sunAzimDeg = azimDeg;
    cloudShadow = cloudShadow_;
    updateSunDir();
}

void VulkanRenderer::setPostParams(int taa, int ssr, int gtao, int bloom, float bloomStr, float dofAmt) {
    if (enableTAA != taa) resetTAAHistory();
    bool wasNeeded = effectPassNeeded();
    enableTAA = taa;
    effectParams.uEnableSSR = ssr;
    effectParams.uEnableGTAO = gtao;
    enableBloom = bloom;
    bloomStrength = bloomStr;
    effectParams.uDofAmount = dofAmt;
    if (initialized && wasNeeded != effectPassNeeded()) {
        vkDeviceWaitIdle(ctx.device);
        updateDescriptors(); // repoint TAA/post/histogram compSrc
    }
}

void VulkanRenderer::setCityParams(float density, float speedMul, int lodOn, int streamRad) {
    trafficDensity = std::clamp(density, 0.0f, 1.0f);
    trafficSpeedMul = std::clamp(speedMul, 0.0f, 2.5f);
    enableLOD = lodOn ? 1 : 0;
    world.setStreamRadius(streamRad);
}

void VulkanRenderer::setDriveMode(bool enabled) {
    driveMode = enabled;
    camAnimating = false;
    if (enabled) {
        physics.playerCar.reset({1.1f, 0.58f, camTarget.z});
    }
    resetTAAHistory();
}

void VulkanRenderer::setDriveControls(float throttle, float brake, float steer, bool handbrake) {
    physics.setDriveControls(throttle, brake, steer, handbrake);
}

void VulkanRenderer::regenerateCity(uint32_t seed) {
    world.regenerateCity(seed);
}

void VulkanRenderer::setDebugMode(int mode) {
    roadParams.uDebugMode = mode;
    resetTAAHistory();
}

std::vector<uint8_t> VulkanRenderer::exportPbrMap(int debugMode) {
    const uint32_t sz = 2048;
    std::vector<uint8_t> out(sz * sz * 4, 0);
    if (!initialized) return out;

    vkDeviceWaitIdle(ctx.device);

    int prevQuality = currentQuality;
    currentQuality = 3;
    bakeRoadMaps(true);
    updateDescriptors();

    VulkanImage expImg = ctx.createImage(sz, sz, 1, 1, VK_FORMAT_R8G8B8A8_UNORM,
                                         VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
    expImg.view = ctx.createImageView(expImg.image, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_ASPECT_COLOR_BIT);
    VkRenderPass rpExp = createColorRP(ctx.device, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    VkFramebuffer fbExp = createFB(ctx.device, rpExp, {expImg.view}, sz, sz);
    VkPipeline pipeExp = createGraphicsPipeline(ctx.device, rpExp, plRoad,
        ctx.loadShaderModule("shaders/road.vert.spv"), ctx.loadShaderModule("shaders/road.frag.spv"),
        false, false, false, VK_CULL_MODE_NONE, false);

    RoadUBO expU = roadParams;
    expU.uDebugMode = debugMode;
    expU.uIsBaking = 1;
    void* p = nullptr;
    vkMapMemory(ctx.device, uboRoadBuf[0].memory, 0, sizeof(RoadUBO), 0, &p);
    std::memcpy(p, &expU, sizeof(RoadUBO));
    vkUnmapMemory(ctx.device, uboRoadBuf[0].memory);

    VulkanBuffer readBuf = ctx.createBuffer(sz * sz * 4, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                                            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);

    VkCommandBuffer cmd = ctx.beginSingleTimeCommands();
    VkRenderPassBeginInfo rp{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO, nullptr, rpExp, fbExp, {{0,0}, {sz, sz}}, 0, nullptr};
    vkCmdBeginRenderPass(cmd, &rp, VK_SUBPASS_CONTENTS_INLINE);
    setVP(cmd, sz, sz);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeExp);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, plRoad, 0, 1, &dsRoad[0], 0, nullptr);
    Mat4 id = Mat4::identity();
    vkCmdPushConstants(cmd, plRoad, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(Mat4), &id);
    VkDeviceSize off = 0;
    vkCmdBindVertexBuffers(cmd, 0, 1, &meshRoad.vb.buffer, &off);
    vkCmdBindIndexBuffer(cmd, meshRoad.ib.buffer, 0, VK_INDEX_TYPE_UINT32);
    vkCmdDrawIndexed(cmd, meshRoad.indexCount, 1, 0, 0, 0);
    vkCmdEndRenderPass(cmd);

    VkBufferImageCopy reg{0, 0, 0, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {0, 0, 0}, {sz, sz, 1}};
    vkCmdCopyImageToBuffer(cmd, expImg.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, readBuf.buffer, 1, &reg);
    ctx.endSingleTimeCommands(cmd);

    vkMapMemory(ctx.device, readBuf.memory, 0, sz * sz * 4, 0, &p);
    std::memcpy(out.data(), p, sz * sz * 4);
    vkUnmapMemory(ctx.device, readBuf.memory);

    ctx.destroyBuffer(readBuf);
    vkDestroyPipeline(ctx.device, pipeExp, nullptr);
    vkDestroyFramebuffer(ctx.device, fbExp, nullptr);
    vkDestroyRenderPass(ctx.device, rpExp, nullptr);
    ctx.destroyImage(expImg);

    currentQuality = prevQuality;
    updateDescriptors();
    return out;
}

std::string VulkanRenderer::getHudStats() const {
    float dist = (camPos - camTarget).length();
    char buf[240];
    if (driveMode) {
        std::snprintf(buf, sizeof(buf),
                      "FPS: %d | %.0f km/h | Chunks: %d | Inst: %u | NPCs: %d | %.0f%%",
                      currentFps, physics.playerCar.speedKmh, world.getActiveChunkCount(), lastOpaqueCount, animSystem.getNPCCount(), renderScale * 100.0f);
    } else {
        std::snprintf(buf, sizeof(buf),
                      "FPS: %d | ECS: %zu | Chunks: %d | Cars: %d | NPCs: %d | %.1fm | %.0f%%",
                      currentFps, world.getECSEntityCount(), world.getActiveChunkCount(), world.getVehicleCount(), animSystem.getNPCCount(), dist, renderScale * 100.0f);
    }
    return std::string(buf);
}

void VulkanRenderer::destroy() {
    if (!initialized) return;
    vkDeviceWaitIdle(ctx.device);

    destroyRenderTargets();
    auto killFB = [&](VkFramebuffer& fb) { if (fb) { vkDestroyFramebuffer(ctx.device, fb, nullptr); fb = VK_NULL_HANDLE; } };
    killFB(fbBakeALow); killFB(fbBakeBLow); killFB(fbBakeAMed); killFB(fbBakeBMed);
    killFB(fbBakeAEpic); killFB(fbBakeBEpic); killFB(fbDetail); killFB(fbShadow); killFB(fbBrdfLUT);
    for (int f = 0; f < 6; ++f) {
        killFB(cubeFaceFBs[f]);
        if (cubeFaceViews[f]) vkDestroyImageView(ctx.device, cubeFaceViews[f], nullptr);
    }

    ctx.destroyImage(texA_Low); ctx.destroyImage(texB_Low);
    ctx.destroyImage(texA_Med); ctx.destroyImage(texB_Med);
    ctx.destroyImage(texA_Epic); ctx.destroyImage(texB_Epic);
    ctx.destroyImage(texDetail); ctx.destroyImage(texContactAO); ctx.destroyImage(texBRDFLut);
    ctx.destroyImage(cubeEnvProbe); ctx.destroyImage(shadowImage);

    destroyMesh(meshQuad);
    destroyMesh(meshRoad);
    destroyMesh(meshCurb);
    destroyMesh(meshSky);
    for (int m = 0; m < NUM_CITY_MESHES; ++m) destroyMesh(cityMeshes[m]);
    destroyMesh(meshSkinnedNPC);

    ctx.destroyBuffer(uboBakeBuf);
    ctx.destroyBuffer(uboProbeBuf);
    for (int i = 0; i < MAX_FRAMES_IN_FLIGHT; ++i) {
        VulkanBuffer* perFrameBufs[] = {
            &uboSkyBuf[i], &uboRoadBuf[i], &uboShadowBuf[i], &uboCityBuf[i],
            &uboCullMainBuf[i], &uboCullShadowBuf[i], &uboBloomBuf[i], &uboEffectBuf[i],
            &uboTaaBuf[i], &uboPostBuf[i],
            &ssboInstances[i], &ssboVisibleMain[i], &ssboVisibleShadow[i],
            &ssboDrawCmdsMain[i], &ssboDrawCmdsShadow[i], &ssboNPCs[i], &ssboBones[i],
            &uboClusterBuf[i], &uboHistBuf[i], &ssboLights[i], &ssboClusters[i], &ssboHistogram[i]
        };
        for (auto* b : perFrameBufs) ctx.destroyBuffer(*b);
        if (semImageAvailable[i]) vkDestroySemaphore(ctx.device, semImageAvailable[i], nullptr);
        if (semRenderFinished[i]) vkDestroySemaphore(ctx.device, semRenderFinished[i], nullptr);
        if (fenceInFlight[i]) vkDestroyFence(ctx.device, fenceInFlight[i], nullptr);
    }

    VkPipeline pipes[] = {pipeBake, pipeBrdfLUT, pipeSky, pipeSkyProbe, pipeRoad, pipeCityShadow, pipeCity, pipeCityAlpha, pipeSkinnedShadow, pipeSkinned, pipeCull, pipeBloom, pipeEffect, pipeTaa, pipePost, pipeClusterCull, pipeHistogram};
    for (auto p : pipes) if (p) vkDestroyPipeline(ctx.device, p, nullptr);

    VkPipelineLayout pls[] = {plBake, plBrdfLUT, plSky, plRoad, plCityShadow, plCity, plSkinnedShadow, plSkinned, plCull, plBloom, plEffect, plTaa, plPost, plCluster, plHistogram};
    for (auto pl : pls) if (pl) vkDestroyPipelineLayout(ctx.device, pl, nullptr);

    VkDescriptorSetLayout dsls[] = {dslBake, dslBrdfLUT, dslSky, dslRoad, dslCityShadow, dslCity, dslSkinnedShadow, dslSkinned, dslCull, dslBloom, dslEffect, dslTaa, dslPost, dslCluster, dslHistogram};
    for (auto d : dsls) if (d) vkDestroyDescriptorSetLayout(ctx.device, d, nullptr);

    if (rpRGBA8) vkDestroyRenderPass(ctx.device, rpRGBA8, nullptr);
    if (rpHDRColor) vkDestroyRenderPass(ctx.device, rpHDRColor, nullptr);
    if (rpSceneHDR) vkDestroyRenderPass(ctx.device, rpSceneHDR, nullptr);
    if (rpShadow) vkDestroyRenderPass(ctx.device, rpShadow, nullptr);

    audio.destroy();
    ctx.cleanup();
    initialized = false;
}
