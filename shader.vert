#version 450
layout(location = 0) in vec3 inPosition;
layout (location=1) in vec3 inNormal;
layout(location = 2) in vec3 inColor;

layout(location = 0) out vec4 AFragColor;
layout (location=1) out vec3 Normal;
layout(location = 2) out vec3 lightDir;
layout(location=3) out vec3 viewDir;

layout(set = 0, binding = 0) uniform ObjectData{
	mat4 mvp;
	mat4 worldModel;
	vec4 colorTint;
  vec3 lightDir;
  vec3 viewPos;
} ubo;
void main(){
	vec4 worldPos = ubo.worldModel* vec4(inPosition, 1.0);
	mat3 normalMatrix = transpose(inverse(mat3(ubo.worldModel)));
	Normal = normalize(normalMatrix * inNormal);

  lightDir = ubo.lightDir;
	if(ubo.colorTint.rgb == vec3(1.0)) {
		AFragColor = vec4(1.0);
	}else{
		AFragColor = vec4(inColor, 1.0) * ubo.colorTint;
	}
	viewDir = ubo.viewPos - worldPos.xyz;
  gl_Position = ubo.mvp * vec4(inPosition, 1.0);  
}
