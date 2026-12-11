#include "application.hpp"

#include <imgui.h>

#include <cstring>
#include <iostream>

#include "cone.hpp"
#include "math.hpp"

namespace application {

namespace {

// ---------------------------------------------------------------------------
// Состояние сцены
// ---------------------------------------------------------------------------
struct AppState {
    // --- Орбитальная камера ---
    float cameraYaw = 30.0f;        // градусы
    float cameraPitch = 20.0f;      // градусы
    float cameraDistance = 4.0f;    // радиус орбиты
    float cameraFov = 60.0f;        // градусы

    // --- Направленный свет ---
    math::Vec3 lightDirection = { -0.3f, -1.0f, -0.5f }; // куда светит
    math::Vec3 lightColor = { 1.0f, 1.0f, 1.0f };
    float lightIntensity = 1.0f;

    // --- Материал ---
    math::Vec3 materialAlbedo = { 0.6f, 0.6f, 0.8f };
    math::Vec3 materialSpecularColor = { 1.0f, 1.0f, 1.0f };
    float materialShininess = 32.0f;

    // --- Ambient ---
    math::Vec3 ambientColor = { 1.0f, 1.0f, 1.0f };
    float ambientIntensity = 0.1f;

    // --- Трансформация объекта  ---
    float objectYaw = 0.0f;
    float objectPitch = 0.0f;
    float objectScale = 1.0f;
};

AppState state;

// ---------------------------------------------------------------------------
// Vulkan-ресурсы
// ---------------------------------------------------------------------------
struct SceneResources {
    geometry::Mesh mesh;

    graphics::internal::Buffer vertexBuffer;
    graphics::internal::Buffer indexBuffer;
    graphics::internal::Buffer uniformBuffer;

    VkDescriptorSetLayout descriptorSetLayout = VK_NULL_HANDLE;
    VkDescriptorPool descriptorPool = VK_NULL_HANDLE;
    VkDescriptorSet descriptorSet = VK_NULL_HANDLE;

    VkPipelineLayout pipelineLayout = VK_NULL_HANDLE;
    VkPipeline pipeline = VK_NULL_HANDLE;

    uint32_t indexCount = 0;

    // Раскладка должна точно совпадать с layout(set = 0, binding = 0) в шейдерах.
    // Каждое vec3 сопровождается float для выравнивания до 16 байт (std140).
    struct UniformData {
        math::Mat4 model;
        math::Mat4 view;
        math::Mat4 proj;

        math::Vec3 cameraPos;
        float _pad0;

        math::Vec3 lightDirection;
        float _pad1;

        math::Vec3 lightColor;
        float _pad2;

        math::Vec3 materialAlbedo;
        float materialShininess;

        math::Vec3 materialSpecularColor;
        float _pad3;

        math::Vec3 ambientColor;
        float _pad4;
    } uniform;
};

SceneResources scene;

// ---------------------------------------------------------------------------
// Пайплайн, дескрипторы — без изменений по сравнению с прошлой лабой.
// ---------------------------------------------------------------------------
bool createPipeline() {
    using namespace graphics::internal;

    const std::string shadersDir = getShadersDir();
    VkShaderModule vertModule = loadShaderModule(shadersDir + "/cone.vert.spv");
    VkShaderModule fragModule = loadShaderModule(shadersDir + "/cone.frag.spv");
    if (vertModule == VK_NULL_HANDLE || fragModule == VK_NULL_HANDLE) {
        std::cerr << "Failed to load shaders\n";
        return false;
    }

    const VkPipelineShaderStageCreateInfo shaderStages[] = {
        { .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
          .stage = VK_SHADER_STAGE_VERTEX_BIT,   .module = vertModule, .pName = "main" },
        { .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
          .stage = VK_SHADER_STAGE_FRAGMENT_BIT, .module = fragModule, .pName = "main" },
    };

    const VkVertexInputBindingDescription binding = {
        .binding = 0,
        .stride = sizeof(geometry::Vertex),
        .inputRate = VK_VERTEX_INPUT_RATE_VERTEX,
    };

    const VkVertexInputAttributeDescription attributes[] = {
        { .location = 0, .binding = 0, .format = VK_FORMAT_R32G32B32_SFLOAT,
          .offset = offsetof(geometry::Vertex, position) },
        { .location = 1, .binding = 0, .format = VK_FORMAT_R32G32B32_SFLOAT,
          .offset = offsetof(geometry::Vertex, normal) },
        { .location = 2, .binding = 0, .format = VK_FORMAT_R32G32B32_SFLOAT,
          .offset = offsetof(geometry::Vertex, color) },
    };

    const VkPipelineVertexInputStateCreateInfo vertexInput = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO,
        .vertexBindingDescriptionCount = 1,
        .pVertexBindingDescriptions = &binding,
        .vertexAttributeDescriptionCount = 3,
        .pVertexAttributeDescriptions = attributes,
    };

    const VkPipelineInputAssemblyStateCreateInfo inputAssembly = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO,
        .topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST,
    };

    const VkPipelineViewportStateCreateInfo viewportState = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO,
        .viewportCount = 1,
        .scissorCount = 1,
    };

    const VkPipelineRasterizationStateCreateInfo rasterizer = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO,
        .polygonMode = VK_POLYGON_MODE_FILL,
        .cullMode = VK_CULL_MODE_BACK_BIT,
        .frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE,
        .lineWidth = 1.0f,
    };

    const VkPipelineMultisampleStateCreateInfo multisample = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO,
        .rasterizationSamples = VK_SAMPLE_COUNT_1_BIT,
    };

    const VkPipelineDepthStencilStateCreateInfo depthStencil = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO,
        .depthTestEnable = VK_TRUE,
        .depthWriteEnable = VK_TRUE,
        .depthCompareOp = VK_COMPARE_OP_LESS_OR_EQUAL,
    };

    const VkPipelineColorBlendAttachmentState colorAttachment = {
        .blendEnable = VK_FALSE,
        .colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
                          VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT,
    };

    const VkPipelineColorBlendStateCreateInfo colorBlend = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO,
        .attachmentCount = 1,
        .pAttachments = &colorAttachment,
    };

    const VkDynamicState dynamicStates[] = {
        VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR,
    };
    const VkPipelineDynamicStateCreateInfo dynamicState = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO,
        .dynamicStateCount = 2,
        .pDynamicStates = dynamicStates,
    };

    const VkPipelineLayoutCreateInfo pipelineLayout = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
        .setLayoutCount = 1,
        .pSetLayouts = &scene.descriptorSetLayout,
    };
    if (vkCreatePipelineLayout(getDevice(), &pipelineLayout, nullptr,
                               &scene.pipelineLayout) != VK_SUCCESS) {
        return false;
    }

    const VkGraphicsPipelineCreateInfo pipelineInfo = {
        .sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,
        .stageCount = 2,
        .pStages = shaderStages,
        .pVertexInputState = &vertexInput,
        .pInputAssemblyState = &inputAssembly,
        .pViewportState = &viewportState,
        .pRasterizationState = &rasterizer,
        .pMultisampleState = &multisample,
        .pDepthStencilState = &depthStencil,
        .pColorBlendState = &colorBlend,
        .pDynamicState = &dynamicState,
        .layout = scene.pipelineLayout,
        .renderPass = getRenderPass(),
        .subpass = 0,
    };

    if (vkCreateGraphicsPipelines(getDevice(), VK_NULL_HANDLE, 1, &pipelineInfo,
                                  nullptr, &scene.pipeline) != VK_SUCCESS) {
        return false;
    }

    vkDestroyShaderModule(getDevice(), vertModule, nullptr);
    vkDestroyShaderModule(getDevice(), fragModule, nullptr);
    return true;
}

bool createDescriptorSetLayout() {
    using namespace graphics::internal;
    const VkDescriptorSetLayoutBinding binding = {
        .binding = 0,
        .descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
        .descriptorCount = 1,
        .stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
    };
    const VkDescriptorSetLayoutCreateInfo layoutInfo = {
        .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
        .bindingCount = 1,
        .pBindings = &binding,
    };
    return vkCreateDescriptorSetLayout(getDevice(), &layoutInfo, nullptr,
                                       &scene.descriptorSetLayout) == VK_SUCCESS;
}

bool createDescriptorSet() {
    using namespace graphics::internal;

    const VkDescriptorPoolSize poolSize = {
        .type = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
        .descriptorCount = 1,
    };
    const VkDescriptorPoolCreateInfo poolInfo = {
        .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,
        .maxSets = 1,
        .poolSizeCount = 1,
        .pPoolSizes = &poolSize,
    };
    if (vkCreateDescriptorPool(getDevice(), &poolInfo, nullptr,
                               &scene.descriptorPool) != VK_SUCCESS) {
        return false;
    }

    const VkDescriptorSetAllocateInfo allocInfo = {
        .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
        .descriptorPool = scene.descriptorPool,
        .descriptorSetCount = 1,
        .pSetLayouts = &scene.descriptorSetLayout,
    };
    if (vkAllocateDescriptorSets(getDevice(), &allocInfo,
                                 &scene.descriptorSet) != VK_SUCCESS) {
        return false;
    }

    const VkDescriptorBufferInfo bufferInfo = {
        .buffer = scene.uniformBuffer.buffer,
        .offset = 0,
        .range = sizeof(SceneResources::UniformData),
    };
    const VkWriteDescriptorSet write = {
        .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
        .dstSet = scene.descriptorSet,
        .dstBinding = 0,
        .descriptorCount = 1,
        .descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
        .pBufferInfo = &bufferInfo,
    };
    vkUpdateDescriptorSets(getDevice(), 1, &write, 0, nullptr);
    return true;
}

} // namespace

// ---------------------------------------------------------------------------
// Публичные функции
// ---------------------------------------------------------------------------

bool initialize() {
    using namespace graphics::internal;

    scene.mesh = geometry::createCone(1.0f, 2.0f, 50);
    scene.indexCount = static_cast<uint32_t>(scene.mesh.indices.size());

    const VkDeviceSize vbSize = sizeof(geometry::Vertex) * scene.mesh.vertices.size();
    scene.vertexBuffer = createBuffer(
        vbSize,
        VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
        VMA_MEMORY_USAGE_AUTO, 0);
    if (scene.vertexBuffer.buffer == VK_NULL_HANDLE) return false;
    uploadToBuffer(scene.vertexBuffer, scene.mesh.vertices.data(), vbSize);

    const VkDeviceSize ibSize = sizeof(uint32_t) * scene.mesh.indices.size();
    scene.indexBuffer = createBuffer(
        ibSize,
        VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
        VMA_MEMORY_USAGE_AUTO, 0);
    if (scene.indexBuffer.buffer == VK_NULL_HANDLE) return false;
    uploadToBuffer(scene.indexBuffer, scene.mesh.indices.data(), ibSize);

    scene.uniformBuffer = createBuffer(
        sizeof(SceneResources::UniformData),
        VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
        VMA_MEMORY_USAGE_AUTO,
        VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT |
            VMA_ALLOCATION_CREATE_MAPPED_BIT);
    if (scene.uniformBuffer.buffer == VK_NULL_HANDLE) return false;

    if (!createDescriptorSetLayout()) return false;
    if (!createDescriptorSet()) return false;
    if (!createPipeline()) return false;
    return true;
}

void shutdown() {
    using namespace graphics::internal;
    vkDeviceWaitIdle(getDevice());

    if (scene.pipeline != VK_NULL_HANDLE)
        vkDestroyPipeline(getDevice(), scene.pipeline, nullptr);
    if (scene.pipelineLayout != VK_NULL_HANDLE)
        vkDestroyPipelineLayout(getDevice(), scene.pipelineLayout, nullptr);
    if (scene.descriptorPool != VK_NULL_HANDLE)
        vkDestroyDescriptorPool(getDevice(), scene.descriptorPool, nullptr);
    if (scene.descriptorSetLayout != VK_NULL_HANDLE)
        vkDestroyDescriptorSetLayout(getDevice(), scene.descriptorSetLayout, nullptr);

    destroyBuffer(scene.uniformBuffer);
    destroyBuffer(scene.indexBuffer);
    destroyBuffer(scene.vertexBuffer);
}

void update([[maybe_unused]] double time) {
    ImGui::Begin("Camera & Lighting");

    // --- Камера ---
    if (ImGui::CollapsingHeader("Camera", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::SliderFloat("Yaw", &state.cameraYaw, -180.0f, 180.0f);
        ImGui::SliderFloat("Pitch", &state.cameraPitch, -89.0f, 89.0f);
        ImGui::SliderFloat("Distance", &state.cameraDistance, 1.0f, 20.0f);
        ImGui::SliderFloat("FOV", &state.cameraFov, 10.0f, 120.0f);
    }

    // --- Свет ---
    if (ImGui::CollapsingHeader("Directional light", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::SliderFloat3("Direction", &state.lightDirection.x, -1.0f, 1.0f);
        ImGui::ColorEdit3("Color", &state.lightColor.x);
        ImGui::SliderFloat("Intensity", &state.lightIntensity, 0.0f, 5.0f);
    }

    // --- Материал ---
    if (ImGui::CollapsingHeader("Material", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::ColorEdit3("Albedo", &state.materialAlbedo.x);
        ImGui::ColorEdit3("Specular color", &state.materialSpecularColor.x);
        ImGui::SliderFloat("Shininess", &state.materialShininess, 1.0f, 256.0f);
    }

    // --- Ambient ---
    if (ImGui::CollapsingHeader("Ambient", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::ColorEdit3("Ambient color", &state.ambientColor.x);
        ImGui::SliderFloat("Ambient intensity", &state.ambientIntensity, 0.0f, 1.0f);
    }

    ImGui::End();
}

void render(const graphics::internal::FrameData& fd) {
    using namespace graphics::internal;

    const VkExtent2D extent = getSwapchainExtent();
    const float aspect = static_cast<float>(extent.width) / static_cast<float>(extent.height);

    // --- Орбитальная камера ---
    const float yaw = math::radians(state.cameraYaw);
    const float pitch = math::radians(state.cameraPitch);
    const float cosPitch = std::cos(pitch);
    math::Vec3 eye = {
        state.cameraDistance * cosPitch * std::sin(yaw),
        state.cameraDistance * std::sin(pitch),
        state.cameraDistance * cosPitch * std::cos(yaw),
    };
    const math::Vec3 target = { 0.0f, 0.0f, 0.0f };
    const math::Vec3 up = { 0.0f, 1.0f, 0.0f };
    const math::Mat4 view = math::Mat4::lookAt(eye, target, up);

    // --- Модель (поворот объекта) ---
    math::Mat4 model = math::Mat4::identity();
    model = math::Mat4::multiply(math::Mat4::rotateY(math::radians(state.objectYaw)), model);
    model = math::Mat4::multiply(math::Mat4::rotateX(math::radians(state.objectPitch)), model);
    model = math::Mat4::multiply(math::Mat4::scale({state.objectScale, state.objectScale, state.objectScale}), model);

    // --- Проекция (только перспектива) ---
    const math::Mat4 proj = math::Mat4::perspective(
        math::radians(state.cameraFov), aspect, 0.1f, 100.0f);

    // --- Заполняем uniform ---
    scene.uniform.model = model;
    scene.uniform.view = view;
    scene.uniform.proj = proj;
    scene.uniform.cameraPos = eye;
    scene.uniform._pad0 = 0.0f;

    // Нормализуем направление света, чтобы интенсивность была честной.
    math::Vec3 lightDir = math::normalize(state.lightDirection);
    scene.uniform.lightDirection = lightDir;
    scene.uniform._pad1 = 0.0f;

    scene.uniform.lightColor = {
        state.lightColor.x * state.lightIntensity,
        state.lightColor.y * state.lightIntensity,
        state.lightColor.z * state.lightIntensity,
    };
    scene.uniform._pad2 = 0.0f;

    scene.uniform.materialAlbedo = state.materialAlbedo;
    scene.uniform.materialShininess = state.materialShininess;

    scene.uniform.materialSpecularColor = state.materialSpecularColor;
    scene.uniform._pad3 = 0.0f;

    scene.uniform.ambientColor = {
        state.ambientColor.x * state.ambientIntensity,
        state.ambientColor.y * state.ambientIntensity,
        state.ambientColor.z * state.ambientIntensity,
    };
    scene.uniform._pad4 = 0.0f;

    updateUniformBuffer(scene.uniformBuffer, &scene.uniform, sizeof(scene.uniform));

    // --- Командный буфер ---
    VkCommandBuffer cb = fd.command_buffer;
    vkResetCommandBuffer(cb, 0);

    const VkCommandBufferBeginInfo beginInfo = {
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
        .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT,
    };
    vkBeginCommandBuffer(cb, &beginInfo);

    const VkClearValue clearValues[] = {
        { .color = {{0.05f, 0.05f, 0.08f, 1.0f}} },
        { .depthStencil = {1.0f, 0} },
    };
    const VkRenderPassBeginInfo renderPassBegin = {
        .sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO,
        .renderPass = getRenderPass(),
        .framebuffer = fd.framebuffer,
        .renderArea = { .offset = {0, 0}, .extent = extent },
        .clearValueCount = 2,
        .pClearValues = clearValues,
    };
    vkCmdBeginRenderPass(cb, &renderPassBegin, VK_SUBPASS_CONTENTS_INLINE);

    vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, scene.pipeline);

    const VkViewport viewport = {
        .x = 0.0f, .y = 0.0f,
        .width = static_cast<float>(extent.width),
        .height = static_cast<float>(extent.height),
        .minDepth = 0.0f, .maxDepth = 1.0f,
    };
    vkCmdSetViewport(cb, 0, 1, &viewport);
    const VkRect2D scissor = { .offset = {0, 0}, .extent = extent };
    vkCmdSetScissor(cb, 0, 1, &scissor);

    vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_GRAPHICS,
                            scene.pipelineLayout, 0, 1, &scene.descriptorSet, 0, nullptr);

    const VkDeviceSize offsets[] = {0};
    vkCmdBindVertexBuffers(cb, 0, 1, &scene.vertexBuffer.buffer, offsets);
    vkCmdBindIndexBuffer(cb, scene.indexBuffer.buffer, 0, VK_INDEX_TYPE_UINT32);

    vkCmdDrawIndexed(cb, scene.indexCount, 1, 0, 0, 0);

    vkCmdEndRenderPass(cb);
    vkEndCommandBuffer(cb);
}

} // namespace application