#version 450

layout(location = 0) in vec3 fragNormal;
layout(location = 1) in vec3 fragWorldPos;

layout(location = 0) out vec4 outColor;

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

void main() {
    vec3 N = normalize(fragNormal);
    // Вектор ОТ фрагмента К источнику света (направленный свет).
    // lightDirection задаётся как направление, КУДА светит свет,
    // поэтому для расчёта берём -lightDirection.
    vec3 L = normalize(-ubo.lightDirection);
    // Вектор ОТ фрагмента К камере.
    vec3 V = normalize(ubo.cameraPos - fragWorldPos);
    // Halfway vector для модели Блинна.
    vec3 H = normalize(L + V);

    // Ambient
    vec3 ambient = ubo.ambientColor * ubo.materialAlbedo;

    // Diffuse (Ламберт)
    float diff = max(dot(N, L), 0.0);
    vec3 diffuse = diff * ubo.lightColor * ubo.materialAlbedo;

    // Specular (Блинн)
    float spec = pow(max(dot(N, H), 0.0), ubo.materialShininess);
    vec3 specular = spec * ubo.lightColor * ubo.materialSpecularColor;

    vec3 result = ambient + diffuse + specular;
    outColor = vec4(result, 1.0);
}