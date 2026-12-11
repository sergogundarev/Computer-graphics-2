#version 450

layout(location = 0) in vec3 inPosition;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec3 inColor; // оставляем, но не используем

layout(set = 0, binding = 0) uniform UniformBufferObject {
    mat4 model;
    mat4 view;
    mat4 proj;
    
    vec3 cameraPos;
    float _pad0;
    
    vec3 lightDirection;
    float _pad1;
    
    vec3 lightColor;
    float _pad2;
    
    vec3 materialAlbedo;
    float materialShininess;
    
    vec3 materialSpecularColor;
    float _pad3;
    
    vec3 ambientColor;
    float _pad4;
} ubo;

layout(location = 0) out vec3 fragNormal;
layout(location = 1) out vec3 fragWorldPos;

void main() {
    vec4 worldPos = ubo.model * vec4(inPosition, 1.0);
    gl_Position = ubo.proj * ubo.view * worldPos;

    // Нормаль трансформируем матрицей нормалей.
    // Так как модель масштабируется равномерно, достаточно mat3(model).
    fragNormal = normalize(mat3(ubo.model) * inNormal);
    fragWorldPos = worldPos.xyz;
}