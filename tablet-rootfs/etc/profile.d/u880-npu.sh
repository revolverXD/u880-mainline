# U880 Qualcomm Hexagon NPU (QAIRT / QNN) runtime environment
if [ -d /opt/qairt ]; then
    export QNN_SDK_ROOT=/opt/qairt
    export QAIRT_SDK_ROOT=/opt/qairt
    export ADSP_LIBRARY_PATH="/usr/share/qcom/u880/dsp/cdsp;/opt/qairt/lib/hexagon-v75/unsigned;/opt/qairt/lib/hexagon-v73/unsigned;/usr/lib/dsp/cdsp"
    export DSP_LIBRARY_PATH="$ADSP_LIBRARY_PATH"
    case ":${PATH:-}:" in
        *":/opt/qairt/bin/aarch64-oe-linux-gcc11.2:"*) ;;
        *) export PATH="/opt/qairt/bin/aarch64-oe-linux-gcc11.2:$PATH" ;;
    esac
fi
