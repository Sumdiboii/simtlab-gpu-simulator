mod matrix_validation;
mod reduction_validation;
mod reference;
mod response;
mod simulator;
mod vector_validation;

fn main() -> Result<(), Box<dyn std::error::Error>> {
    let executable = simulator::simulator_executable_path();
    let args: Vec<_> = std::env::args().skip(1).collect();
    if !args.is_empty() {
        if args.len() != 2 || args[0] != "--compare-cuda-vector-jsonl" {
            return Err("usage: simtlab-validator [--compare-cuda-vector-jsonl <file>]".into());
        }
        let count = vector_validation::validate_cuda_jsonl(
            &executable,
            &std::fs::read_to_string(&args[1])?,
        )?;
        println!("validated {count} CUDA vector cases against CPU and SimtLab");
        return Ok(());
    }
    let vectors = vector_validation::validate_vectors(&executable)?;
    let reductions = reduction_validation::validate_reductions(&executable)?;
    let matrices = matrix_validation::validate_matrices(&executable)?;
    let total = vectors + reductions + matrices;
    println!(
        "validated vector: {vectors}, reduction: {reductions}, matrix: {matrices}, total: {total} cases against {}",
        executable.display()
    );
    Ok(())
}
