#version 450
layout (location =0) out vec4 outColor;
layout (location = 0) in vec4 AFragColor;

layout (location=1) in vec3 Normal;
layout (location = 2) in vec3 lightDir;
layout(location = 3) in vec3 viewDir;


void main() {
    float specStrength = 0.6;
    vec3 lightColor = vec3(1.0, 1.0, 1.0);
    vec3 ambient = vec3(0.15);
    vec3 objectColor = AFragColor.xyz;

    vec3 norm = normalize(Normal);
    vec3 lDir = normalize(-lightDir); // Points FROM surface TO light
    float diff = max(dot(norm, lDir), 0.0);
    vec3 diffuse = diff * lightColor;

    vec3 vDir = normalize(viewDir);
    vec3 halfwayDir = normalize(lDir + vDir);
    float spec = pow(max(dot(norm, halfwayDir), 0.0), 64.0);
    vec3 specular = specStrength * spec * lightColor;

    vec3 result = objectColor * (ambient + diffuse) + specular;
    outColor = vec4(result, 1.0);
}
